// license:GPLv3+
// EPX : preuve. Une image sur EPX_VERIF, l'image faite par zones est comparée, pixel par pixel, à la même image refaite en entier.
#pragma once

#include <fstream>
#include "VPin.h"
#include "Epx.h"
#include "RenderPass.h"
#include "RenderDevice.h"
#include "RenderTarget.h"

class EpxVerif final
{
public:
   // EPX_DIFF=n : une image sur n, combien de pixels changent vraiment par rapport a l'image precedente
   void Avant(RenderDevice* const rd, RenderTarget* const finale)
   {
      static const int tous = VPin::Nombre("EPX_DIFF", 0);
      if (tous <= 0 || finale == nullptr || m_finale != finale)
      {
         m_finale = finale;
         return;
      }
      m_diff = true;
      if (++m_n < 100)
         return;
      if (m_pret != 0 && rd->m_epxNumeroImage >= m_pret)
      {
         m_pret = 0;
         Vrai();
      }
      if (m_pret != 0 || (m_n % tous) != 0)
         return;
      Prepare(finale);
      Copie(rd, finale, 0);
      m_suite = true;
   }

   void Image(Epx& epx, RenderDevice* const rd, const vector<RenderPass*>& passes, RenderTarget* const finale)
   {
      if (m_suite)
      {
         m_suite = false;
         Copie(rd, finale, 1);
         epx.Qui(passes, finale, m_qui);
         for (int i = 0; i < 2; i++)
            m_pret = bgfx::readTexture(m_tex[i], m_pix[i].data());
         return;
      }
      static const int tous = VPin::Nombre("EPX_VERIF", 0);
      if (m_diff)
         return;
      if (tous <= 0 || finale == nullptr)
         return;
      m_n++;
      if (m_n < 100)
         return;
      if (m_pret != 0 && rd->m_epxNumeroImage >= m_pret)
      {
         m_pret = 0;
         Compare();
      }
      if (m_pret != 0 || (m_n % tous) != 0)
         return;
      static const bool enquete = VPin::Nombre("EPX_ENQUETE", 0) > 0;
      if (enquete && m_enquetes < 3)
         epx.Temoin(passes, m_trace);
      Prepare(finale);
      Copie(rd, finale, 0);
      // EPX_UTILE=1 : l'image de controle est refaite sans une lampe, chacune son tour. Combien de pixels change-t-elle vraiment ?
      static const bool utile = VPin::Nombre("EPX_UTILE", 0) != 0;
      m_sauf.clear();
      if (utile)
      {
         vector<string> noms;
         for (const RenderPass* const p : passes)
            for (const RenderCommand* const c : p->m_commands)
               if (string n = Epx::NomLampe(c); !n.empty() && std::ranges::find(noms, n) == noms.end())
                  noms.push_back(std::move(n));
         if (!noms.empty())
            m_sauf = *std::ranges::min_element(noms, {}, [&](const string& n) { const auto it = m_essais.find(n); return it == m_essais.end() ? 0 : it->second; });
         m_essais[m_sauf]++;
         Epx::s_sauf = m_sauf;
      }
      for (RenderPass* const p : passes)
         if (!p->m_rt->IsBackBuffer() && p->m_name.find("image d'avant") == string::npos)
            p->Execute(false);
      Epx::s_sauf.clear();
      Copie(rd, finale, 1);
      for (int i = 0; i < 2; i++)
         m_pret = bgfx::readTexture(m_tex[i], m_pix[i].data());
   }

   // EPX_FIGE=n : l'image n est ecrite dans /sortie/fige.brut puis plus rien n'est dessine ; a comparer avec une photo de l'ecran
   bool Fige(RenderDevice* const rd, RenderTarget* const finale, const bool apres)
   {
      static const int n = VPin::Nombre("EPX_FIGE", 0);
      if (n <= 0 || finale == nullptr)
         return false;
      if (apres)
      {
         if (++m_fige == n)
         {
            Prepare(finale);
            Copie(rd, finale, 0);
            m_pret = bgfx::readTexture(m_tex[0], m_pix[0].data());
         }
         return false;
      }
      if (m_fige >= n + 40 && !m_ecrit)
      {
         m_ecrit = true;
         std::ofstream("/sortie/fige.brut", std::ios::binary).write((const char*)m_pix[0].data(), (std::streamsize)m_pix[0].size());
         PLOGI << "EPX fige";
      }
      if (m_fige >= n) m_fige++;
      return m_fige >= n;
   }

private:
   void Prepare(RenderTarget* const finale)
   {
      const uint16_t w = (uint16_t)finale->GetWidth(), h = (uint16_t)finale->GetHeight();
      if (!bgfx::isValid(m_tex[0]) || w != m_w || h != m_h)
      {
         m_w = w; m_h = h;
         m_dix = finale->GetCoreColorFormat() == bgfx::TextureFormat::RGB10A2;
         PLOGI << "EPX verif : format " << (int)finale->GetCoreColorFormat() << (m_dix ? " (10 bits)" : "");
         for (int i = 0; i < 2; i++)
         {
            m_tex[i] = bgfx::createTexture2D(w, h, false, 1, finale->GetCoreColorFormat(), BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
            bgfx::TextureInfo ti;
            bgfx::calcTextureSize(ti, w, h, 1, false, false, 1, finale->GetCoreColorFormat());
            m_octets = (int)(ti.storageSize / ((size_t)w * h));
            m_pix[i].resize((size_t)w * h * m_octets);
         }
      }
   }

   void Vrai()
   {
      size_t n = 0;
      vector<uint8_t> blocs((size_t)(m_w / 8 + 1) * (m_h / 8 + 1)), cases(4096);
      for (int y = 0; y < m_h; y++)
         for (int x = 0; x < m_w; x++)
            if (const size_t k = ((size_t)y * m_w + x) * m_octets; memcmp(&m_pix[0][k], &m_pix[1][k], m_octets) != 0)
            {
               n++;
               blocs[(size_t)(y / 8) * (m_w / 8 + 1) + x / 8] = 1;
               cases[(size_t)(y * 64 / m_h) * 64 + x * 64 / m_w] = 1;
            }
      for (int q = 0; q < 4096; q++)
         if (!m_qui[q].empty()) { auto& e = m_fautes[m_qui[q]]; e[cases[q] ? 1 : 0]++; m_tot[cases[q] ? 1 : 0]++; }
         else if (cases[q]) m_tot[2]++;
      m_parts.push_back(100.f * n / ((size_t)m_w * m_h));
      m_blocs += 6400.f * std::ranges::count(blocs, 1) / ((size_t)m_w * m_h);
      m_cases += 100.f * std::ranges::count(cases, 1) / 4096;
      if (m_parts.size() < 40)
         return;
      std::ranges::sort(m_parts);
      PLOGI << "EPX diff : pixels vraiment changes d'une image a l'autre " << m_parts[20] << " % (moitie), " << m_parts[36] << " % (9 sur 10), " << m_parts[39] << " % (pire) ; par blocs de 8 : " << m_blocs / 40 << " %, par cases : " << m_cases / 40 << " %";
      m_blocs = m_cases = 0;
      PLOGI << "EPX juge : cases refaites pour rien " << m_tot[0] / 40.96 / 40 << " %, a raison " << m_tot[1] / 40.96 / 40 << " %, oubliees " << m_tot[2] / 40.96 / 40 << " %";
      vector<std::pair<std::array<int, 2>, string>> f;
      for (const auto& [nom, e] : m_fautes) f.emplace_back(e, nom);
      std::ranges::sort(f, std::greater {});
      for (size_t i = 0; i < f.size() && i < 30; i++) PLOGI << "EPX faute " << f[i].first[0] / 40.96 / 40 << " % pour rien, " << f[i].first[1] / 40.96 / 40 << " % a raison : " << f[i].second;
      m_fautes.clear(); m_tot = {};
      m_parts.clear();
   }

   void Copie(RenderDevice* const rd, RenderTarget* const finale, const int i)
   {
      RenderTarget::OnFrameFlushed();
      rd->NextView();
      bgfx::setViewFrameBuffer(rd->m_activeViewId, finale->GetCoreFrameBuffer()); // sinon la vue vise une fenetre qui n'existe pas
      bgfx::blit(rd->m_activeViewId, m_tex[i], 0, 0, finale->EpxTexture(), 0, 0, m_w, m_h);
   }

   int Canal(const int i, const size_t k, const int c) const
   {
      if (!m_dix)
         return m_pix[i][k + c];
      uint32_t v;
      memcpy(&v, &m_pix[i][k], 4);
      return (int)((v >> (10 * c)) & 1023) * 255 / 1023;
   }

   void Compare()
   {
      int pire = 0, px = 0, py = 0, x0 = m_w, y0 = m_h, x1 = -1, y1 = -1;
      size_t n = 0, n2 = 0;
      for (int y = 0; y < m_h; y++)
         for (int x = 0; x < m_w; x++)
         {
            const size_t k = ((size_t)y * m_w + x) * 4;
            int d = 0;
            for (int c = 0; c < 3; c++)
               d = max(d, abs(Canal(0, k, c) - Canal(1, k, c)));
            if (d > pire) { pire = d; px = x; py = y; }
            n += d > 0;
            if (d > 2) { n2++; x0 = min(x0, x); x1 = max(x1, x); y0 = min(y0, y); y1 = max(y1, y); }
         }
      m_nb++; m_mauvaises += n2 > 0;
      if (!m_sauf.empty())
      {
         PLOGI << "EPX utile " << m_sauf << " : " << n << " pixels, " << n2 << " visibles, ecart " << pire;
         return;
      }
      // EPX_PIRE=n : garde l'image la plus differente (a partir de l'image n), telle quelle et telle qu'elle devrait etre
      static const int garde = VPin::Nombre("EPX_PIRE", 0);
      static int record = 2000;
      if (garde > 0 && m_n > (uint64_t)garde && n2 > record)
      {
         record = n2 + n2 / 5;
         for (int i = 0; i < 2; i++)
         {
            std::ofstream s(i ? "/sortie/pire-voulue.ppm" : "/sortie/pire-epx.ppm", std::ios::binary);
            s << "P6\n" << m_w << " " << m_h << "\n255\n";
            vector<uint8_t> l((size_t)m_w * m_h * 3);
            for (size_t k = 0; k < (size_t)m_w * m_h; k++) for (int c = 0; c < 3; c++) l[k * 3 + c] = (uint8_t)Canal(i, k * 4, c);
            s.write((const char*)l.data(), (std::streamsize)l.size());
         }
         PLOGI << "EPX pire image gardee : " << n2 << " pixels";
      }
      if (n2 > 0 && m_n > (uint64_t)VPin::Nombre("EPX_ENQUETE", 0) && !m_trace.empty() && m_enquetes < 3)
      {
         m_enquetes++;
         const int cx = px * 64 / m_w, cy = py * 64 / m_h;
         for (int i = 0; i < 2; i++)
         {
            std::ofstream s("/sortie/enquete-" + std::to_string(m_enquetes) + (i ? "-voulue" : "-epx") + ".ppm", std::ios::binary);
            s << "P6\n" << m_w << " " << m_h << "\n255\n";
            vector<uint8_t> l((size_t)m_w * m_h * 3);
            for (size_t k = 0; k < (size_t)m_w * m_h; k++) for (int c = 0; c < 3; c++) l[k * 3 + c] = (uint8_t)Canal(i, k * 4, c);
            s.write((const char*)l.data(), (std::streamsize)l.size());
         }
         PLOGI << "EPX enquete case " << cx << "," << cy;
         for (const auto& t : m_trace)
         {
            const bool dans = cx >= t.boite.x0 && cx <= t.boite.x1 && cy >= t.boite.y0 && cy <= t.boite.y1, trait = t.aContour && ((t.contour.l[cy] >> cx) & 1);
            if (dans || t.nom.find("CHANGE") != string::npos)
               PLOGI << "EPX trace " << (dans ? "D" : "-") << (t.aContour ? (trait ? "C" : "c") : "?") << " " << t.nom << " [" << (int)t.boite.x0 << "," << (int)t.boite.y0 << "," << (int)t.boite.x1 << "," << (int)t.boite.y1 << "]";
         }
      }
      PLOGI << "EPX verif " << m_nb << " : " << n << " pixels differents, " << n2 << " visibles, pire ecart " << pire << "/255 en " << px << "," << py << (n2 ? " zone " + std::to_string(x0) + "," + std::to_string(y0) + " a " + std::to_string(x1) + "," + std::to_string(y1) : string()) << " ; images avec un ecart visible : " << m_mauvaises;
   }

   uint64_t m_n = 0;
   string m_sauf;
   std::map<string, int> m_essais;
   vector<Epx::Trace> m_trace; int m_enquetes = 0;
   vector<string> m_qui;
   std::map<string, std::array<int, 2>> m_fautes;
   std::array<int, 3> m_tot {};
   int m_fige = 0;
   bool m_ecrit = false;
   bool m_diff = false, m_suite = false;
   RenderTarget* m_finale = nullptr;
   vector<float> m_parts;
   float m_blocs = 0, m_cases = 0;
   int m_octets = 4;
   uint32_t m_pret = 0;
   bool m_dix = false;
   int m_w = 0, m_h = 0, m_nb = 0, m_mauvaises = 0;
   bgfx::TextureHandle m_tex[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
   vector<uint8_t> m_pix[2];
};
