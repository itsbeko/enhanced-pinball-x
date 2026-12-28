// license:GPLv3+
// EPX : affichage par zones, pour n'importe quelle table et sans préparation.
// Une image de flipper change peu d'une fois sur l'autre. Pour chaque dessin, EPX garde son empreinte (matrices, matière, textures,
// lumière...) et la place qu'il prend à l'écran. Seules les zones dont un dessin a changé sont refaites, avec exactement les mêmes
// dessins que VPX (bille, ombres, reflets et transparences compris) : l'image reste la même, au pixel près.
// EPX_ZONES=0 coupe, EPX_MESURE=1 écrit les temps, EPX_VERIF=n compare au rendu complet une image sur n.
#pragma once

#include "VPin.h"
#include "EpxRect.h"
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include "EpxPerf.h"
#include "EpxCopie.h"
#include "EpxMatiere.h"
#include "EpxNoire.h"
#include "RenderPass.h"
#include "RenderCommand.h"
#include "RenderDevice.h"
#include "RenderTarget.h"
#include "Shader.h"
#include "Sampler.h"
#include "unordered_dense.h"
#include <bit>
#include <deque>
#include <span>

class Epx final
{
   struct Cible;
   struct Memoire;

public:
   static constexpr int N = 64; // l'écran est découpé en 64 x 64 cases
   static string NomLampe(const RenderCommand* const c) { return c->m_command == RenderCommand::RC_DRAW_MESH && c->m_shader == c->m_rd->m_lightShader ? c->m_mb->m_name : string(); }
   static bool Actif() { static const bool v = VPin::On("EPX_ZONES"); return v; }

   using Boite = EpxBoite;
   using Rect = EpxRect;

   struct Zone
   {
      uint64_t l[N] = {};
      static uint64_t Masque(const Boite& b) { return (~0ull >> (63 - (b.x1 - b.x0))) << b.x0; }
      void Ajoute(const Boite& b)
      {
         if (b.Vide())
            return;
         const uint64_t m = Masque(b);
         for (int y = b.y0; y <= b.y1; y++)
            l[y] |= m;
      }
      void Ajoute(const Zone& z) { for (int y = 0; y < N; y++) l[y] |= z.l[y]; }
      void Garde(const Boite& b)
      {
         const uint64_t m = b.Vide() ? 0 : Masque(b);
         for (int y = 0; y < N; y++)
            l[y] = (y >= b.y0 && y <= b.y1) ? l[y] & m : 0;
      }
      void Pleine() { memset(l, 0xFF, sizeof(l)); }
      bool Vide() const { uint64_t v = 0; for (const uint64_t a : l) v |= a; return v == 0; }
      int Cases() const { int n = 0; for (const uint64_t a : l) n += std::popcount(a); return n; }
      bool Contient(const Zone& z) const { for (int y = 0; y < N; y++) if (z.l[y] & ~l[y]) return false; return true; }
      bool operator==(const Zone& z) const { return memcmp(l, z.l, sizeof(l)) == 0; }
      void Elargit(const int kx, const int ky)
      {
         for (int i = 0; i < kx; i++)
            for (uint64_t& a : l)
               a |= (a << 1) | (a >> 1);
         for (int i = 0; i < ky; i++)
         {
            uint64_t p = 0;
            for (int y = 0; y < N; y++)
            {
               const uint64_t a = l[y];
               l[y] = a | p | (y + 1 < N ? l[y + 1] : 0);
               p = a;
            }
         }
      }
   };

   static constexpr uint64_t FENETRE = 1500; // images sans changement avant qu'un dessin soit dit fixe
   enum Mode { M_NORMAL, M_SAUTE, M_ZONES };
   inline static bool s_sansVide = false; // ne pas vider la cible avant ces dessins
   inline static string s_sauf; // etude EPX_UTILE : lampe retiree de l'image de controle
   inline static bool s_actif = false; // image faite par EPX, pas la preuve
   inline static const vector<Rect>* s_rects = nullptr; // zones de la passe en cours (fil de rendu seulement)

   // Contenu refait hors de l'affichage normal (décor fixe au chargement...) : tout ce qui le lit devra être refait
   void HorsImage(const vector<RenderPass*>& passes)
   {
      for (const RenderPass* p : passes)
      {
         Cible& c = GetCible(p->m_rt);
         c.neuf = true;
         c.valide = false;
      }
   }

   void Analyse(const vector<RenderPass*>& passes)
   {
      const uint64_t t0 = usec(); uint64_t tp = t0;
      const auto pointe = [&](const int k) { const uint64_t a = usec(); m_etapes[k] += a - tp; tp = a; };
      m_travail = 60000;
      m_image++;
      m_calme = m_bouge ? 0 : m_calme + 1;
      m_bouge = false;
      m_infos.clear();
      m_ordre.clear();
      m_mode.assign(passes.size(), M_NORMAL);
      Retient(passes);
      // 1. Ce qui a changé de soi-même, et comment chaque cible est remplie
      for (size_t i = 0; i < passes.size(); i++)
      {
         RenderPass* const p = passes[i];
         Cible& c = GetCible(p->m_rt);
         if (c.image != m_image)
         {
            c.avant = c.image + 1 == m_image ? c.sale : Zone {};
            c.image = m_image;
            c.premiere = i;
            c.propre = Zone {};
            c.partagee = false;
            c.zonable = !p->m_rt->IsBackBuffer() && p->m_rt->m_nLayers == 1 && !p->m_rt->IsMSAA() && !p->m_commands.empty() && Remplit(p->m_commands[0], p->m_rt, p->m_commands.size() == 1);
            m_ordre.push_back(p->m_rt);
            c.age++;
            c.rang = c.rangAvant = 0;
            c.scene = c.zonable && p->m_commands[0]->m_command == RenderCommand::RC_COPY && p->m_commands[0]->m_copyDepth && p->m_rt->HasDepth() && p->m_commands.size() > 1;
         }
         else if (!Suite(p))
            c.partagee = true;
         c.derniere = i;
         const size_t debut = m_infos.size();
         for (RenderCommand* const cmd : p->m_commands)
            Regarde(c, cmd, p->m_rt);
         m_debuts.resize(passes.size() + 1);
         m_debuts[i] = debut;
         m_debuts[i + 1] = m_infos.size();
      }
      pointe(0);
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         for (auto it = c.objets.begin(); it != c.objets.end();)
            if (it->second.vu != m_image)
            {
               c.propre.Ajoute(it->second.boite);
               it = c.objets.erase(it);
            }
            else
               ++it;
         if (!c.valide)
            c.propre.Pleine();
         c.sale = c.propre;
      }
      // 2. De combien chaque case peut changer, dans l'ordre de l'image
      m_lus.clear();
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         for (int k = 0; k < N * N; k++)
            c.d[k] = ((c.propre.l[k / N] >> (k % N)) & 1) ? ENORME : 0.f;
      }
      for (size_t i = 0; i < passes.size(); i++)
      {
         Cible& c = GetCible(passes[i]->m_rt);
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
         {
            const Info& f = m_infos[k];
            if (f.lampe > 0.f)
               for (const Lampe& l : *f.cases)
                  c.d[l.c] += f.lampe * l.a;
            else if (f.change)
            {
               Remplir(c.d, f.boite, f.contour);
               Remplir(c.d, f.ancienne, f.memeForme ? f.contour : nullptr);
            }
            for (int s = 0; s < f.nSources && !f.boite.Vide(); s++)
            {
               const Champ* const e = Lit(m_sources[f.source + s], i, c);
               if (e)
                  for (int y = f.boite.y0; y <= f.boite.y1; y++)
                     for (uint64_t l = f.contour ? f.contour->l[y] : Ligne(f.boite); l; l &= l - 1)
                     {
                        const int x = std::countr_zero(l);
                        c.d[y * N + x] += (*e)[y * N + x];
                     }
            }
         }
         if (i == c.derniere)
            Attend(c, passes, c.scene ? EpxPerf::Attente() : c.zonable && passes[i]->m_rt->m_name.starts_with("PostProcess") ? EpxPerf::AttenteFlou() : 0.f);
      }
      pointe(1);
      // On ne redessine une case que si la somme de ses changements depuis son dernier dessin peut se voir
      static const float seuil = getenv("EPX_SEUIL") ? (float)atof(getenv("EPX_SEUIL")) : 1.f / 131072.f;
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (!c.aReste)
            c.reste.fill(0.f);
         c.aReste = true;
         c.sale = Zone {};
         for (int y = 0; y < N; y++)
         {
            uint64_t l = 0;
            for (int x = 0; x < N; x++)
            {
               float& r = c.reste[y * N + x];
               r += c.d[y * N + x];
               l |= (uint64_t)(r > seuil) << x;
            }
            c.sale.l[y] = l;
         }
      }
      // Cases qui changent souvent
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (!c.valide || c.neuf)
         { // tout est refait de force : les photos ne valent plus rien
            m_photosPerdues = true;
            continue;
         }
         for (int y = 0; y < N; y++)
         {
            uint64_t l = 0;
            for (int x = 0; x < N; x++) l |= (uint64_t)(c.d[y * N + x] > 0.f) << x;
            if (l & ~c.recent.l[y]) { c.recent.l[y] |= l; c.version++; }
            for (; l; l &= l - 1) c.vu[y * N + std::countr_zero(l)] = m_image;
         }
         if ((m_image % 256) == 0)
         {
            bool parti = false;
            for (int q = 0; q < N * N; q++)
               if (((c.recent.l[q / N] >> (q % N)) & 1) && c.vu[q] + FENETRE < m_image) { c.recent.l[q / N] &= ~(1ull << (q % N)); parti = true; }
            if (parti) { c.version++; c.generation++; }
         }
      }
      for (const auto& [rt, c] : m_cibles)
         m_photosPerdues |= c.neuf;
      const bool memoire = Contenus(passes);
      // Copies : seulement les cases que quelqu'un peut lire. Les autres sont notees, et recopiees le jour ou elles servent.
      // Copie prise au milieu d'une image : hors des zones refaites, la source contient deja l'image finie d'avant.
      // Les deux regles s'entrainent l'une l'autre : on recommence jusqu'a ce que plus rien ne bouge.
      struct Copie { size_t i; Zone tout; };
      static thread_local vector<Copie> copies;
      copies.clear();
      for (size_t i = 0; i < passes.size(); i++)
      {
         Cible& c = GetCible(passes[i]->m_rt);
         if (!c.zonable || c.premiere != c.derniere || passes[i]->m_commands.size() != 1 || passes[i]->m_commands[0]->m_command != RenderCommand::RC_COPY || passes[i]->m_name.find("image d'avant") != string::npos)
            continue;
         Copie k { i, c.sale };
         k.tout.Ajoute(c.omis);
         c.sale = Zone {};
         copies.push_back(k);
      }
      bool stable = false;
      for (int tour = 0; tour < 12 && !stable; tour++)
      {
         stable = true;
         for (const Copie& cp : copies)
         {
            const size_t i = cp.i;
            Cible& c = GetCible(passes[i]->m_rt);
            const Cible& src0 = GetCible(m_sources[m_infos[m_debuts[i]].source].rt);
            const bool milieu = memoire && src0.scene && src0.image == m_image && src0.premiere < i && src0.derniere > i;
            Zone besoin;
            for (size_t j = 0; j < passes.size(); j++)
               for (size_t k = m_debuts[j]; k < m_debuts[j + 1]; k++)
                  for (int s = 0; s < m_infos[k].nSources; s++)
                     if (const Source& src = m_sources[m_infos[k].source + s]; src.rt == passes[i]->m_rt)
                     {
                        Zone z;
                        const Info& f = m_infos[k];
                        const Cible& qui = GetCible(passes[j]->m_rt);
                        const bool exact = milieu && j > i && qui.scene && !qui.partagee; // la scene ne se redessine que dans ses cases a refaire, jamais a cote
                        if (exact)
                        {
                           if (f.contour) z = *f.contour;
                           else z.Ajoute(f.boite);
                           for (int y = 0; y < N; y++) z.l[y] &= qui.sale.l[y];
                           if (z.Vide()) continue;
                        }
                        if (src.kx < 0) z.Pleine();
                        else if (exact) ;
                        else if (f.contour) z = *f.contour;
                        else z.Ajoute(f.boite);
                        z.Elargit(max(0, (int)src.kx), max(0, (int)src.ky));
                        besoin.Ajoute(z);
                     }
            for (int y = 0; y < N; y++)
            {
               const uint64_t s = cp.tout.l[y] & besoin.l[y];
               if (s & ~c.sale.l[y]) { c.sale.l[y] |= s; stable = false; }
               c.omis.l[y] = cp.tout.l[y] & ~c.sale.l[y];
            }
         }
         for (size_t i = 0; i < passes.size(); i++)
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               for (int s = 0; s < m_infos[k].nSources; s++)
               {
                  const Source& src = m_sources[m_infos[k].source + s];
                  Cible& o = GetCible(src.rt);
                  if (o.image != m_image || o.premiere >= i || o.derniere <= i || (!src.copie && o.partagee))
                     continue;
                  const Cible& c = GetCible(passes[i]->m_rt);
                  if (c.sale.Vide())
                     continue;
                  Zone z = c.sale;
                  if (c.partagee || !c.zonable)
                     z.Pleine();
                  if (!o.sale.Contient(z))
                  {
                     o.sale.Ajoute(z);
                     stable = false;
                  }
               }
      }
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         for (int y = 0; y < N; y++) c.colle.l[y] &= ~c.sale.l[y]; // redessinee quand meme : quelqu'un lit son etat intermediaire
      }
      pointe(2);
      // Liste complete des dessins d'une image, pour etude
      static const int liste = VPin::Nombre("EPX_LISTE", 0);
      if (liste > 0 && m_image == (uint64_t)liste)
         for (size_t i = 0; i < passes.size(); i++)
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
            {
               const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
               const Info& f = m_infos[k];
               string lus;
               for (int s = 0; s < f.nSources; s++) lus += " " + m_sources[f.source + s].rt->m_name;
               const RenderState& rs = cmd->m_renderState;
               PLOGI << "EPX liste " << i << " " << passes[i]->m_rt->m_name << " " << k - m_debuts[i] << " " << (cmd->IsDrawCommand() ? Shader::GetTechniqueName(cmd->m_shaderState->m_technique) : cmd->m_command == RenderCommand::RC_COPY ? "COPIE"s : "VIDE"s) << (cmd->m_isTransparent ? " T" : " O") << " a" << rs.GetRenderState(RenderState::ALPHABLENDENABLE)
                     << "/" << rs.GetRenderState(RenderState::SRCBLEND) << "/" << rs.GetRenderState(RenderState::DESTBLEND) << "/" << rs.GetRenderState(RenderState::BLENDOP) << " z" << rs.GetRenderState(RenderState::ZENABLE) << rs.GetRenderState(RenderState::ZWRITEENABLE) << " "
                     << (f.boite.Vide() ? 0. : 100. * (f.boite.x1 - f.boite.x0 + 1) * (f.boite.y1 - f.boite.y0 + 1) / (N * N)) << "% [" << (int)f.boite.x0 << "," << (int)f.boite.y0 << "," << (int)f.boite.x1 << "," << (int)f.boite.y1 << "] " << (cmd->m_command == RenderCommand::RC_DRAW_MESH ? cmd->m_mb->m_name + " vb" + std::to_string(cmd->m_mb->m_vb->m_count) + " n" + std::to_string(cmd->m_mb->m_vb->m_epxPos.size() / 3) + " x" + std::to_string(cmd->m_mb->m_vb->m_epxMin[0]) + "/" + std::to_string(cmd->m_mb->m_vb->m_epxMax[0]) + " z" + std::to_string(cmd->m_mb->m_vb->m_epxMin[2]) + "/" + std::to_string(cmd->m_mb->m_vb->m_epxMax[2]) + " d" + std::to_string(cmd->m_startIndex) + " y" + std::to_string(cmd->m_mb->m_vb->m_epxMin[1]) + "/" + std::to_string(cmd->m_mb->m_vb->m_epxMax[1]) + (cmd->m_mb->m_vb->m_epxFou ? " FOU" : "") + (Bornes(cmd) ? "" : " SANS") + Premiers(cmd) : ""s) << " i" << cmd->m_indicesCount << (f.change ? " CHANGE" : "") << lus;
            }
      // 3. Que faire de chaque passe
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (!stable)
         {
            c.sale.Pleine();
            c.colle = Zone {};
         }
         for (int y = 0; y < N; y++)
            for (uint64_t l = c.sale.l[y]; l; l &= l - 1)
               c.reste[y * N + std::countr_zero(l)] = c.attente[y * N + std::countr_zero(l)] = 0.f;
         if (c.memoire)
            Range(c);
         c.rects.clear();
         if (rt->IsBackBuffer())
            c.mode = !c.sale.Vide() ? M_NORMAL : M_SAUTE; // rien n'a change : cette fenetre garde son image
         else if (c.sale.Vide())
            c.mode = M_SAUTE;
         else if (c.partagee || !c.zonable)
            c.mode = M_NORMAL;
         else
         {
            if (c.scene)
            {
               Decoupe(c.sale, c.rects, rt->GetWidth(), rt->GetHeight(), 0, memoire ? 100000 : 200);
               for (const Rect& q : c.rects) c.sale.Ajoute(q.b);
            }
            else
               Decoupe(c.sale, c.rects, rt->GetWidth(), rt->GetHeight());
            // Temoin : oublie expres une zone, pour verifier que EPX_VERIF le voit
            static const bool sabote = VPin::Nombre("EPX_SABOTE", 0) != 0;
            if (sabote && rt->m_name.starts_with("PostProcess"))
               c.rects.pop_back();
            c.mode = !c.scene && c.sale.Cases() > N * N * 9 / 10 ? M_NORMAL : M_ZONES;
         }
         c.valide = true;
      }
      // Une copie prise au milieu d'une image se fait sur les memes rectangles que sa source, jamais plus : a cote, la source contient l'image finie
      for (size_t i = 0; i < passes.size(); i++)
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
            for (int s = 0; s < m_infos[k].nSources; s++)
            {
               const Source& src = m_sources[m_infos[k].source + s];
               const Cible& o = GetCible(src.rt);
               Cible& c = GetCible(passes[i]->m_rt);
               if (!src.copie || o.image != m_image || o.premiere >= i || o.derniere <= i || c.mode != M_ZONES)
                  continue;
               c.mode = o.mode;
               c.rects.clear();
               for (const Rect& r : o.rects)
                  c.rects.push_back(EnPixels(r.b, passes[i]->m_rt->GetWidth(), passes[i]->m_rt->GetHeight()));
            }
      for (size_t i = 0; i < passes.size(); i++)
         m_mode[i] = GetCible(passes[i]->m_rt).mode;
      m_nListes = 0;
      pointe(3);
      for (RenderTarget* const rt : m_ordre)
         if (Cible& c = GetCible(rt); c.scene && c.mode == M_ZONES)
            Partage(passes, rt, c);
      for (RenderTarget* const rt : m_ordre)
         if (Cible& c = GetCible(rt); c.scene)
            c.sale.Ajoute(c.colle); // pour la suite, ces cases ont change comme les autres
      pointe(4);
      m_photosPerdues = false;
      // EPX_CASE=numero : tout ce qui arrive a une case de la scene
      static const int suivie = VPin::Nombre("EPX_CASE", 0);
      static int lignes = 0;
      if (suivie > 0 && lignes < 900)
         for (RenderTarget* const rt : m_ordre)
         {
            Cible& c = GetCible(rt);
            if (!c.scene || rt->m_name.find("BackBuffer") == string::npos) continue;
            const int cx = suivie % N, cy = suivie / N;
            const bool sale = (c.sale.l[cy] >> cx) & 1;
            string s; uint64_t e = 1; int n = 0;
            for (size_t i = c.premiere; i <= c.derniere; i++)
               if (passes[i]->m_rt == rt)
                  for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++, n++)
                  {
                     const Info& f = m_infos[k];
                     if (cx < f.boite.x0 || cx > f.boite.x1 || cy < f.boite.y0 || cy > f.boite.y1) continue;
                     const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
                     e = Melange(e, f.h);
                     bool envoye = false;
                     if (cmd->m_epxRects) for (const Rect& r : *cmd->m_epxRects) envoye |= cx >= r.b.x0 && cx <= r.b.x1 && cy >= r.b.y0 && cy <= r.b.y1;
                     s += " " + std::to_string(n) + (cmd->IsDrawCommand() ? "i" + std::to_string(cmd->m_indicesCount) : "copie"s) + (envoye ? "+" : f.contour && !((f.contour->l[cy] >> cx) & 1) ? "c" : "-") + (cmd->m_isTransparent ? "T" : "O") + std::to_string(f.h % 997);
                  }
            static uint64_t avant = 0;
            if (e != avant || sale)
            {
               lignes++;
               PLOGI << "EPX case " << m_image << (sale ? " refaite" : " PAS refaite") << " mode " << (int)c.mode << " depart " << (c.photo ? c.photo->depart[suivie] : 0) << " :" << s;
            }
            avant = e;
         }
      for (auto& [rt, c] : m_cibles)
         c.neuf = false;
      m_cpu += usec() - t0;
      if (EpxNoire::Actif())
      {
         EpxNoire::Image& im = EpxNoire::Ici().Cours();
         im.analyse = (float)(usec() - t0) / 1000.f;
         im.dessins = (int)m_infos.size();
         im.perdues = m_photosPerdues;
         for (RenderTarget* const rt : m_ordre)
            if (const Cible& c = GetCible(rt); rt->m_name.starts_with("BackBuffer") && rt->HasDepth() && !rt->IsBackBuffer())
            {
               int n = 0;
               for (const Rect& r : c.rects) n += (r.b.x1 - r.b.x0 + 1) * (r.b.y1 - r.b.y0 + 1);
               im.part = c.mode == M_SAUTE ? 0.f : c.mode == M_NORMAL ? 100.f : 100.f * (float)n / (N * N);
               im.rects = (int)c.rects.size();
               im.casesScene = c.sale.Cases();
               break;
            }
      }
      Compte(passes);
   }

   // Empreinte de ce que chaque case contiendra : ses dessins dans l'ordre, et l'empreinte de tout ce qu'ils lisent.
   // Puis, dans la scene, les cases dont l'etat est deja en memoire sont reprises au lieu d'etre redessinees.
   bool Contenus(const vector<RenderPass*>& passes)
   {
      static const int nPages = VPin::Nombre("EPX_MEMOIRE", 0);
      for (auto& [rt, c] : m_cibles)
         c.colle = Zone {};
      if (nPages <= 0)
         return false;
      for (auto& [rt, c] : m_cibles)
         if (c.neuf)
         {
            const uint64_t v = Melange(Melange(0xE7A7, c.numero), ++m_serie); // contenu venu d'ailleurs : jamais le meme
            for (int q = 0; q < N * N; q++) c.contenu[q] = Melange(v, q);
            c.tampon++;
         }
      for (size_t i = 0; i < passes.size(); i++)
      {
         Cible& c = GetCible(passes[i]->m_rt);
         if (c.sale.Vide() || passes[i]->m_rt->IsBackBuffer())
            continue;
         if (c.premiere == i)
         {
            c.impur = Zone {};
            for (int y = 0; y < N; y++)
               for (uint64_t l = c.sale.l[y]; l; l &= l - 1) { const int q = y * N + std::countr_zero(l); c.contenu[q] = Melange(c.numero, q); }
            c.tampon++;
         }
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
         {
            const Info& f = m_infos[k];
            if (f.boite.Vide() || f.nul)
               continue;
            const Cible* o[8]; int kx[8], ky[8]; uint64_t partout = 5; int n = 0;
            for (int s = 0; s < f.nSources; s++)
            {
               const Source& src = m_sources[f.source + s];
               Cible& so = GetCible(src.rt);
               Cumule(so);
               if (src.kx < 0 || n == 8)
                  partout = Melange(partout, so.somme[N * (N + 1) + N]);
               else { o[n] = &so; kx[n] = src.kx; ky[n++] = src.ky; }
            }
            for (int y = f.boite.y0; y <= f.boite.y1; y++)
            {
               const uint64_t ici = (f.contour ? f.contour->l[y] : Ligne(f.boite)) & c.sale.l[y];
               if (f.bille) c.impur.l[y] |= ici;
               for (uint64_t l = ici; l; l &= l - 1)
               {
                  const int x = std::countr_zero(l);
                  uint64_t h = Melange(Melange(c.contenu[y * N + x], f.h), partout);
                  for (int s = 0; s < n; s++)
                  {
                     const int x0 = max(0, x - kx[s]), x1 = min(N, x + kx[s] + 1), y0 = max(0, y - ky[s]), y1 = min(N, y + ky[s] + 1);
                     const auto& S = o[s]->somme;
                     h = Melange(h, S[y1 * (N + 1) + x1] - S[y0 * (N + 1) + x1] - S[y1 * (N + 1) + x0] + S[y0 * (N + 1) + x0]);
                  }
                  c.contenu[y * N + x] = h;
               }
            }
         }
         c.tampon++;
      }
      bool une = false;
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (!c.scene || !c.zonable || c.partagee || !c.valide || c.neuf || c.sale.Vide())
            continue;
         une = true;
         if (!c.memoire)
            c.memoire = std::make_unique<Memoire>();
         for (auto& p : c.memoire->pages) p.colle = p.range = Zone {};
         for (int y = 0; y < N; y++)
            for (uint64_t l = c.sale.l[y] & ~c.impur.l[y]; l; l &= l - 1)
            {
               const int x = std::countr_zero(l), q = y * N + x;
               for (auto& p : c.memoire->pages)
                  if (p.cle[q] == c.contenu[q])
                  {
                     p.colle.l[y] |= 1ull << x;
                     p.quand[q] = m_image;
                     c.colle.l[y] |= 1ull << x;
                     break;
                  }
            }
         for (int y = 0; y < N; y++) c.sale.l[y] &= ~c.colle.l[y];
      }
      return une;
   }
   static void Cumule(Cible& c)
   {
      if (c.sommeTampon == c.tampon)
         return;
      c.sommeTampon = c.tampon;
      for (int x = 0; x <= N; x++) c.somme[x] = 0;
      for (int y = 0; y < N; y++)
      {
         uint64_t ligne = 0;
         c.somme[(y + 1) * (N + 1)] = 0;
         for (int x = 0; x < N; x++)
         {
            ligne += Melange(c.contenu[y * N + x], 0x51ED + y * N + x);
            c.somme[(y + 1) * (N + 1) + x + 1] = c.somme[y * (N + 1) + x + 1] + ligne;
         }
      }
   }
   // Ou garder les cases qui vont etre redessinees : a la place de l'etat le plus ancien
   void Range(Cible& c)
   {
      static const int nPages = VPin::Nombre("EPX_MEMOIRE", 0);
      Memoire& m = *c.memoire;
      bool veut = false;
      if (!c.scene || c.partagee || !c.valide || c.neuf)
      {
         for (auto& p : m.pages) p.range = p.colle = Zone {};
         return;
      }
      for (int y = 0; y < N; y++)
         for (uint64_t l = c.sale.l[y] & ~c.impur.l[y]; l; l &= l - 1)
         {
            const int x = std::countr_zero(l), q = y * N + x;
            int mieux = -1;
            bool deja = false;
            for (int k = 0; k < (int)m.pages.size(); k++)
            {
               deja |= m.pages[k].cle[q] == c.contenu[q];
               if (mieux < 0 || m.pages[k].quand[q] < m.pages[mieux].quand[q]) mieux = k;
            }
            if (deja)
               continue;
            // Un etat vu pour la premiere fois est seulement note : la plupart ne reviennent jamais, les ranger couterait pour rien
            uint64_t* const v = &m.vus[(size_t)q * Memoire::VUS];
            if (std::find(v, v + Memoire::VUS, c.contenu[q]) == v + Memoire::VUS)
            {
               v[m.rang[q]++ % Memoire::VUS] = c.contenu[q];
               continue;
            }
            if (mieux < 0 || m.pages[mieux].quand[q] != 0)
               veut = true;
            if (mieux < 0)
               continue;
            auto& p = m.pages[mieux];
            p.cle[q] = c.contenu[q];
            p.quand[q] = m_image;
            p.range.l[y] |= 1ull << x;
            m_ranges++;
         }
      m_reprises += c.colle.Cases();
      if (veut && (int)m.pages.size() < nPages)
         m.pages.emplace_back(); // sa memoire est prise a l'image suivante
   }
   // Avant la premiere passe de la scene : les cases connues ; apres la derniere : les nouvelles
   void Colle(RenderPass* const p, const size_t i, const bool apres)
   {
      Cible& c = GetCible(p->m_rt);
      if (!c.memoire || !c.scene || (apres ? c.derniere : c.premiere) != i)
         return;
      RenderTarget* const rt = p->m_rt;
      RenderDevice* const rd = rt->GetRenderDevice();
      for (auto& page : c.memoire->pages)
      {
         if (!page.rt)
            page.rt.reset(rt->Duplicate("EpxMemoire"));
         const Zone& z = apres ? page.range : page.colle;
         if (z.Vide())
            continue;
         vector<Rect> v;
         Decoupe(z, v, rt->GetWidth(), rt->GetHeight(), 0, 100000);
         RenderTarget* const de = apres ? rt : page.rt.get();
         RenderTarget* const vers = apres ? page.rt.get() : rt;
         vers->Activate();
         if (!EpxCopie::Fait(rd, de, vers, true, v))
            for (const bool couleur : { true, false })
               for (const Rect& q : v)
                  de->CopyTo(vers, couleur, !couleur, q.x, q.y, q.w, q.h, q.x, q.y, q.w, q.h, -1);
      }
   }

   // Remplit les photos en attente, avant l'image
   void Photographie(const vector<RenderPass*>& passes)
   {
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (!c.scene || !c.photo || c.mode != M_ZONES || c.photo->aFaire.Vide())
            continue;
         Photo& ph = *c.photo;
         static const vector<Rect> rien;
         s_rects = &rien;
         Zone reste = ph.aFaire;
         int n = 0;
         for (size_t i = c.premiere; i <= c.derniere; i++)
         {
            if (passes[i]->m_rt != rt)
               continue;
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++, n++)
            {
               RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
               for (int y = 0; y < N; y++)
                  for (uint64_t l = reste.l[y]; l; l &= l - 1)
                     if (const int x = std::countr_zero(l); ph.bloc[y * N + x] <= n) reste.l[y] &= ~(1ull << x);
               if (n == 0)
               {
                  ph.rt->Activate();
                  vector<Rect> v;
                  Decoupe(reste, v, rt->GetWidth(), rt->GetHeight(), 0, 1000);
                  if (!EpxCopie::Fait(cmd->m_rd, cmd->m_copyFrom, ph.rt.get(), true, v))
                  for (const bool couleur : { true, false })
                     for (const Rect& r : v)
                        cmd->m_copyFrom->CopyTo(ph.rt.get(), couleur, !couleur, r.x, r.y, r.w, r.h, r.x, r.y, r.w, r.h, cmd->m_copySrcLayer);
                  continue;
               }
               if (!cmd->IsDrawCommand() || m_infos[k].nul)
                  continue;
               vector<Rect> v;
               Couvre(reste, m_infos[k], v, rt->GetWidth(), rt->GetHeight());
               if (v.empty())
                  continue;
               const vector<Rect>* const avant = cmd->m_epxRects;
               cmd->m_epxRects = &v;
               cmd->Execute(1, false);
               cmd->m_epxRects = avant;
            }
         }
         s_rects = nullptr;
         ph.aFaire = Zone {};
      }
   }

   // Vers la fenetre : seulement ce qui a change depuis que l'image rendue par l'ecran a ete dessinee (il en tourne deux a quatre)
   bool VersEcran(RenderPass* const p, bool& fait)
   {
      if (Prouve() && LaPreuve().rt == p->m_rt && !p->m_commands.empty())
         LaPreuve().rt = nullptr; // le contenu change avant la comparaison
      static const bool actif = VPin::On("EPX_ECRAN");
      Cible& c = GetCible(p->m_rt);
      if (p->m_commands.empty())
         return false;
      size_t i = c.premiere;
      while (i < c.derniere && m_debuts[i + 1] == m_debuts[i]) i++;
      const bool seul = m_debuts[c.derniere + 1] == m_debuts[i] + 1; // un seul dessin en tout vers cette fenetre
      Zone z;
      const Cible* o = nullptr;
      bool autre = false;
      if (actif && p->m_commands.size() == 1 && p->m_commands[0]->IsDrawCommand() && p->m_commands[0]->m_shader == p->m_commands[0]->m_rd->m_FBShader && seul)
         if (const Info& f = m_infos[m_debuts[i]]; f.nSources == 1 && !f.change && f.boite.x0 == 0 && f.boite.y0 == 0 && f.boite.x1 == N - 1 && f.boite.y1 == N - 1)
         {
            RenderTarget* const s = m_sources[f.source].rt;
            autre = s->GetWidth() != p->m_rt->GetWidth() || s->GetHeight() != p->m_rt->GetHeight(); // definition reduite : l'agrandissement lit aussi les pixels voisins
            o = &GetCible(s);
         }
      const bool points = o == nullptr && actif && Afficheur(p, z);
      if (points)
         ;
      else if (o == nullptr || o->mode == M_NORMAL || o->image != m_image)
         z.Pleine();
      else
      {
         for (const Rect& r : o->rects) z.Ajoute(r.b);
         static const bool oublie = VPin::Nombre("EPX_SABOTE", 0) == 5; // temoin : la bordure oubliee doit se voir au controle
         if (autre && !oublie) z.Elargit(1, 1);
      }
      for (int k = 5; k > 0; k--) c.histoire[k] = c.histoire[k - 1];
      c.histoire[0] = z;
      if (p->m_commands.size() == 2 && m_infos[m_debuts[i] + 1].change)
         CompteAfficheur(points, z);
      if (o == nullptr && !points)
      {
         static int dit = 0;
         if (dit++ == 2000 && actif)
            PLOGI << "EPX ecran : " << p->m_name << " dessins " << p->m_commands.size() << " sources " << m_infos[m_debuts[i]].nSources << " change " << m_infos[m_debuts[i]].change << " boite " << (int)m_infos[m_debuts[i]].boite.x0 << " " << (int)m_infos[m_debuts[i]].boite.y0 << " " << (int)m_infos[m_debuts[i]].boite.x1 << " " << (int)m_infos[m_debuts[i]].boite.y1 << " passes " << c.premiere << " " << c.derniere;
         return false;
      }
      Zone u;
      static const vector<Rect> tout { Rect { Boite {}, 0, 0, 0xFFFF, 0xFFFF } };
      for (int age = 1; age <= 5; age++)
      {
         vector<Rect> v;
         if (age < 5)
         {
            u.Ajoute(c.histoire[age - 1]);
            Decoupe(u, v, p->m_rt->GetWidth(), p->m_rt->GetHeight(), 4, 24);
         }
         else
            v.push_back(EnPixels(Boite {}, p->m_rt->GetWidth(), p->m_rt->GetHeight()));
         RenderTarget::OnFrameFlushed(); // une vue par age possible
         s_rects = &v;
         s_sansVide = points && age < 5; // le reste de la fenetre est deja bon
         m_age = age < 5 ? age : 7;
         p->m_rt->Activate();
         epx_age((uint16_t)p->m_rt->GetRenderDevice()->m_activeViewId, (uint8_t)m_age);
         fait |= p->Execute(false);
         s_rects = nullptr;
         s_sansVide = false;
      }
      RenderTarget::OnFrameFlushed();
      static const int prouve = VPin::Nombre("EPX_AFFVERIF", 0); // 1 : afficheur, 2 : plateau
      static int quand = 0;
      if (points ? prouve == 1 : prouve == 2 && z.Cases() < N * N && ++quand % 60 == 0)
         Demande(p, 0);
      return true;
   }

   // Fenetre faite d'un fond vide puis d'afficheurs opaques dont seuls des points ont change ?
   bool Afficheur(const RenderPass* const p, Zone& z)
   {
      const Cible& c = GetCible(p->m_rt);
      if (c.premiere != c.derniere || !c.propre.Vide() || c.neuf || p->m_commands.size() < 2 || p->m_commands[0]->m_command != RenderCommand::RC_CLEAR)
         return false;
      const size_t d = m_debuts[c.premiere];
      Zone tout;
      for (size_t k = 1; k < p->m_commands.size(); k++)
      {
         const RenderCommand* const cmd = p->m_commands[k];
         const RenderState& rs = cmd->m_renderState;
         if (!cmd->IsDrawCommand() || cmd->m_shader != cmd->m_rd->m_DMDShader || rs.GetRenderState(RenderState::ALPHABLENDENABLE) != RenderState::RS_FALSE || rs.GetRenderState(RenderState::ZENABLE) != RenderState::RS_FALSE)
            return false;
         const Info& f = m_infos[d + k];
         if (!f.change)
            continue;
         if (f.points == nullptr)
            return false;
         tout.Ajoute(*f.points);
      }
      if (tout.Vide())
         return false;
      z = tout;
      return true;
   }

   void CompteAfficheur(const bool points, const Zone& z)
   {
      static const bool mesure = VPin::Nombre("EPX_MESURE", 0) > 0;
      if (!mesure)
         return;
      static int n = 0, partiels = 0, cases = 0;
      n++; partiels += points; cases += points ? z.Cases() : N * N;
      if (n < 300)
         return;
      PLOGI << "EPX afficheur : " << n << " changements, par morceaux " << 100.f * partiels / n << " %, surface refaite " << 100.f * cases / n / (N * N) << " % en moyenne";
      n = partiels = cases = 0;
   }

   // Preuve de l'afficheur (EPX_AFFVERIF=1) : photo de la fenetre apres un dessin par morceaux, puis, si rien n'a change a l'image suivante, photo du dessin complet
   struct Vue { vector<uint8_t> px; int w = 0, h = 0; };
   struct Preuve { std::mutex verrou; Vue v[2]; uint64_t image = 0; const RenderTarget* rt = nullptr; int faites = 0, fausses = 0; };
   static Preuve& LaPreuve() { static Preuve p; return p; }
   static bool Prouve() { static const bool v = VPin::Nombre("EPX_AFFVERIF", 0) != 0; return v; }
   void Demande(const RenderPass* const p, const int quoi)
   {
      if (!Prouve())
         return;
      Preuve& q = LaPreuve();
      const std::lock_guard<std::mutex> g(q.verrou);
      q.image = m_image;
      q.rt = p->m_rt;
      q.v[quoi].px.clear();
      bgfx::requestScreenShot(p->m_rt->GetCoreFrameBuffer(), quoi == 0 ? "epx:morceaux" : "epx:complet");
   }
   // EPX_AFFVERIF=2 : le plateau vient d'etre photographie, l'image suivante ne fait que le renvoyer en entier
   static bool PlateauAComparer(const vector<RenderPass*>& passes)
   {
      static const bool v = VPin::Nombre("EPX_AFFVERIF", 0) == 2;
      if (!v || LaPreuve().rt == nullptr)
         return false;
      for (const RenderPass* const p : passes)
         if (p->m_rt == LaPreuve().rt)
            return true;
      return false;
   }
   // La fenetre n'a pas change depuis la photo : la refaire en entier pour comparer
   bool Refaire(RenderPass* const p, bool& fait)
   {
      if (!Prouve() || !p->m_rt->IsBackBuffer())
         return false;
      Preuve& q = LaPreuve();
      {
         const std::lock_guard<std::mutex> g(q.verrou);
         if (q.rt != p->m_rt || p->m_commands.empty())
            return false;
         q.rt = nullptr;
      }
      Cible& c = GetCible(p->m_rt);
      for (int k = 5; k > 0; k--) c.histoire[k] = c.histoire[k - 1];
      c.histoire[0] = Zone {}; // meme contenu
      fait |= p->Execute(false);
      Demande(p, 1);
      LaPreuve().rt = nullptr;
      return true;
   }
   static bool Photo2(const char* const nom, const uint32_t w, const uint32_t h, const uint32_t pas, const void* const px)
   {
      if (strncmp(nom, "epx:", 4) != 0)
         return false;
      Preuve& q = LaPreuve();
      const std::lock_guard<std::mutex> g(q.verrou);
      Vue& v = q.v[nom[4] == 'm' ? 0 : 1];
      v.w = w; v.h = h; v.px.resize((size_t)w * h * 4);
      for (uint32_t y = 0; y < h; y++) memcpy(v.px.data() + (size_t)y * w * 4, (const uint8_t*)px + (size_t)y * pas, (size_t)w * 4);
      if (nom[4] == 'm' || q.v[0].px.size() != v.px.size())
         return true;
      int n = 0, pire = 0, ou = 0; uint64_t allumes = 0;
      for (size_t i = 0; i < v.px.size(); i += 4)
      {
         int e = 0;
         for (int k = 0; k < 3; k++) { e = max(e, abs((int)v.px[i + k] - (int)q.v[0].px[i + k])); }
         allumes += v.px[i] + v.px[i + 1] + v.px[i + 2] > 250;
         n += e != 0;
         if (e > pire) { pire = e; ou = (int)(i / 4); }
      }
      if (n != 0 && q.fausses < 3)
         for (int k = 0; k < 2; k++)
            if (FILE* const f = fopen(("/sortie/afficheur-" + std::to_string(q.fausses) + (k ? "-complet.ppm" : "-morceaux.ppm")).c_str(), "wb"))
            {
               fprintf(f, "P6 %u %u 255\n", w, h);
               for (size_t i = 0; i < v.px.size(); i += 4) { const uint8_t* const s = q.v[k].px.data() + i; const uint8_t o[3] { s[2], s[1], s[0] }; fwrite(o, 1, 3, f); }
               fclose(f);
            }
      q.v[0].px.clear();
      q.faites++; q.fausses += n != 0;
      if (n != 0 ? q.fausses <= 20 : q.faites % 50 == 1)
         PLOGI << "EPX preuve afficheur " << q.faites << " : " << n << " pixels differents sur " << w * h << ", pire ecart " << pire << "/255 en " << ou % w << "," << ou / w << ", pixels allumes " << allumes << " ; images fausses " << q.fausses;
      return true;
   }

   // Enquete : tout ce qui se dessine dans la scene a cette image, pour expliquer un ecart trouve plus tard
   struct Trace { string nom; Boite boite, ancienne; Zone contour; bool aContour; };
   void Temoin(const vector<RenderPass*>& passes, vector<Trace>& v)
   {
      v.clear();
      for (size_t i = 0; i < passes.size(); i++)
      {
         if (passes[i]->m_rt->IsBackBuffer()) continue;
         Cible& c = GetCible(passes[i]->m_rt);
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
         {
            const Info& f = m_infos[k];
            const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
            Trace t { std::to_string(i) + ":" + std::to_string(k - m_debuts[i]) + " " + passes[i]->m_rt->m_name + "(mode " + std::to_string((int)c.mode) + ") " + (cmd->IsDrawCommand() ? Shader::GetTechniqueName(cmd->m_shaderState->m_technique) : "copie"s) + " i" + std::to_string(cmd->m_indicesCount) + (f.change ? " CHANGE" : "") + (f.lampe > 0.f ? " lampe " + std::to_string(f.lampe) : ""s) + (f.vivant ? " vivant" : "") + (f.nul ? " eteinte" : "") + f.dit, f.boite, f.ancienne, {}, f.contour != nullptr };
            for (int s = 0; s < f.nSources; s++) t.nom += " <" + m_sources[f.source + s].rt->m_name + " " + std::to_string((int)m_sources[f.source + s].kx);
            if (f.contour) t.contour = *f.contour;
            v.push_back(t);
         }
         Trace s { std::to_string(i) + " SALE " + passes[i]->m_rt->m_name, Boite {}, Boite {}, c.sale, true };
         v.push_back(s);
      }
   }

   // Etude : pour chaque case d'une cible jugee changee, le dessin qui l'a decide
   void Qui(const vector<RenderPass*>& passes, const RenderTarget* const rt, vector<string>& qui)
   {
      qui.assign(N * N, string());
      std::array<float, N * N> pire {};
      Cible& c = GetCible(const_cast<RenderTarget*>(rt));
      int n = 0;
      for (size_t i = c.premiere; i <= c.derniere; i++)
      {
         if (passes[i]->m_rt != rt)
            continue;
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++, n++)
         {
            const Info& f = m_infos[k];
            const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
            const auto note = [&](const int q, const float v, const string& pourquoi) {
               if (!((c.sale.l[q / N] >> (q % N)) & 1) || v <= pire[q]) return;
               pire[q] = v;
               qui[q] = std::to_string(n) + " " + (cmd->IsDrawCommand() ? Shader::GetTechniqueName(cmd->m_shaderState->m_technique) : "copie"s) + " " + pourquoi;
            };
            if (f.lampe > 0.f)
               for (const Lampe& l : *f.cases) note(l.c, f.lampe * l.a, "lampe");
            else if (f.change)
            {
               static thread_local Champ e;
               e.fill(0.f);
               Remplir(e, f.boite, f.contour);
               Remplir(e, f.ancienne, f.memeForme ? f.contour : nullptr);
               for (int q = 0; q < N * N; q++) if (e[q] > 0.f) note(q, e[q], "change");
            }
            for (int s = 0; s < f.nSources && !f.boite.Vide(); s++)
               if (const Champ* const e = Lit(m_sources[f.source + s], i, c))
                  for (int y = f.boite.y0; y <= f.boite.y1; y++)
                     for (uint64_t l = f.contour ? f.contour->l[y] : Ligne(f.boite); l; l &= l - 1)
                        note(y * N + std::countr_zero(l), (*e)[y * N + std::countr_zero(l)], "lit " + m_sources[f.source + s].rt->m_name);
         }
      }
      for (int q = 0; q < N * N; q++)
         if (((c.sale.l[q / N] >> (q % N)) & 1) && qui[q].empty()) qui[q] = "copie en route ou fusion";
         else if (!qui[q].empty()) qui[q] += pire[q] > 1e6f ? " (entier)" : pire[q] > 1e-2f ? " (fort)" : pire[q] > 1e-4f ? " (faible)" : " (infime)";
   }

   Mode ModeDe(const size_t i) const { return m_mode[i]; }
   const vector<Rect>* RectsDe(RenderTarget* const rt) { return &GetCible(rt).rects; }
   void Oublie(const RenderTarget* rt) { m_cibles.erase(rt); }

private:
   struct Lampe { uint16_t c; float a; }; // case, et part de l'intensite qu'elle peut y recevoir au plus
   struct Objet { std::unique_ptr<Zone> points; uint64_t pointsDe = 0; unsigned int pointsVersion = 0; std::map<ShaderUniforms, uint64_t> detail; std::unique_ptr<vector<Lampe>> cases; std::unique_ptr<Zone> contour, portee; uint64_t porteeDe = 0; uint64_t contourDe = 0; int contourPret = 0; uint64_t change = 0; int rang = 0; uint64_t fixe = 0, casesDe = 0; float couleur[4] {}; uint64_t empreinte = 0, vu = 0, position = 0; Boite boite; };
   // Champ : pour chaque case, de combien l'image peut avoir change au plus (lumiere lineaire). ENORME = change sans limite connue.
   static constexpr float ENORME = 1e9f;
   using Champ = std::array<float, N * N>;
   enum Lecture : uint8_t { L_MARGE, L_FLOU_H, L_FLOU_V, L_HALO }; // voisinage, flou horizontal ou vertical, coupure du halo
   struct Source { RenderTarget* rt; int8_t kx, ky; bool copie; Lecture type = L_MARGE; int n = 0; float gain = 1.f; };
   struct Info { Boite boite, ancienne; const Zone* contour = nullptr; const Zone* points = nullptr; /* afficheur : seules ces cases changent */ bool change = false; bool memeForme = false, vivant = false, nul = false, bille = false; uint64_t h = 0, forme = 0; string dit; float lampe = 0.f; const vector<Lampe>* cases = nullptr; int nSources = 0; size_t source = 0; };
   // Photo du decor : pour chaque case, l'image exacte (couleur et profondeur) apres ses premiers dessins, tant qu'ils ne changent pas
   struct Photo
   {
      std::unique_ptr<RenderTarget> rt;
      std::array<uint64_t, N * N> etat {}, voulu {}, depuis {}; // empreinte de ce que contient la photo ; de ce qu'elle pourrait contenir ; depuis quand
      std::array<uint16_t, N * N> depart {}, bloc {}; // premier dessin a refaire en partant de la photo ; premier dessin vivant
      uint64_t structure = 0;
      Zone aFaire;
      vector<std::pair<int, Boite>> billes; // elles bougent sans arret : suivies a chaque image, sans tout recalculer
   };
   // Memoire d'etats : des cases finies de la scene, rangees avec l'empreinte exacte de tout ce qui les a faites
   struct Memoire
   {
      struct Page { std::unique_ptr<RenderTarget> rt; std::array<uint64_t, N * N> cle {}, quand {}; Zone colle, range; };
      vector<Page> pages;
      static constexpr int VUS = 32;
      vector<uint64_t> vus = vector<uint64_t>(N * N * VUS); // derniers etats passes, sans leur image
      std::array<uint8_t, N * N> rang {};
   };
   struct Cible
   {
      std::array<uint64_t, N * N> contenu {}; // empreinte de ce que contient chaque case
      std::array<uint64_t, (N + 1) * (N + 1)> somme; // sommes cumulees de contenu
      uint64_t tampon = 1, sommeTampon = 0;
      Zone impur, colle; // cases avec une bille ; cases reprises de la memoire
      std::unique_ptr<Memoire> memoire;
      unsigned int numero = 0;
      uint64_t image = 0;
      size_t premiere = 0, derniere = 0;
      bool valide = false, neuf = false, partagee = false, zonable = false;
      Mode mode = M_NORMAL;
      Zone propre, sale, avant;
      Champ d, reste; // changement de cette image ; petits changements pas encore redessines
      Champ attente {}; // mode performance : changements de lumiere trop faibles pour etre vus, gardes pour plus tard
      std::array<uint8_t, N * N> calme {}; // images de suite sans changement, avant la mise a jour finale
      bool aReste = false;
      vector<Rect> rects;
      uint64_t age = 0;
      int rang = 0, rangAvant = 0; // ordre des dessins, cette image et la precedente
      Zone omis; // copie : cases perimees que personne ne lit
      Zone recent; // cases qui ont change il y a peu
      std::array<uint64_t, N * N> vu {};
      uint64_t version = 1, generation = 1;
      bool scene = false; // commence par une copie du decor, puis des dessins : une photo est utile
      std::unique_ptr<Photo> photo;
      Zone histoire[6]; // fenetre : ce qui a change aux dernieres images montrees
      ankerl::unordered_dense::map<uint64_t, Objet> objets;
   };

   static uint64_t Ligne(const Boite& b) { return b.Vide() ? 0 : Zone::Masque(b); }
   static void Remplir(Champ& d, const Boite& b, const Zone* const contour, const float valeur = ENORME)
   {
      for (int y = b.y0; y <= b.y1; y++)
         for (uint64_t l = contour ? contour->l[y] : Ligne(b); l; l &= l - 1)
         {
            float& v = d[y * N + std::countr_zero(l)];
            v = max(v, valeur);
         }
   }

   // Vrai contour d'une piece : toutes les cases touchees par ses triangles, un peu elargi
   static bool Contour(const RenderCommand* c, const Boite& b, Zone& z)
   {
      const VertexBuffer* const vb = c->m_mb->m_vb.get();
      const IndexBuffer* const ib = c->m_mb->m_ib.get();
      const ShaderState* const s = c->m_shaderState;
      const float* const vp = (const float*)Valeur(s, SHADER_matRotViewProj);
      const float* const cam = (const float*)Valeur(s, SHADER_cameraPosWorld);
      const float* const m = (const float*)Valeur(s, SHADER_matWorld);
      if (!vp || !cam || vb->m_epxPos.empty())
         return false;
      const unsigned int nv = (unsigned int)(vb->m_epxPos.size() / 3);
      static thread_local vector<float> ec;
      ec.resize((size_t)nv * 2);
      static thread_local vector<float> hom; // position avant la perspective, pour couper ce qui passe derriere la camera
      hom.resize((size_t)nv * 3);
      constexpr float PRES = 1e-4f;
      for (unsigned int i = 0; i < nv; i++)
      {
         if (!EpxSain(&vb->m_epxPos[i * 3]))
         {
            ec[i * 2] = FLT_MAX; // sommet inutilise
            continue;
         }
         float x = vb->m_epxPos[i * 3], y = vb->m_epxPos[i * 3 + 1], w = vb->m_epxPos[i * 3 + 2];
         if (m)
         {
            const float a = x * m[0] + y * m[4] + w * m[8] + m[12], e = x * m[1] + y * m[5] + w * m[9] + m[13], d = x * m[2] + y * m[6] + w * m[10] + m[14];
            x = a; y = e; w = d;
         }
         x -= cam[0]; y -= cam[1]; w -= cam[2];
         const float q = x * vp[3] + y * vp[7] + w * vp[11] + vp[15];
         const float hx = x * vp[0] + y * vp[4] + w * vp[8] + vp[12], hy = x * vp[1] + y * vp[5] + w * vp[9] + vp[13];
         hom[i * 3] = hx; hom[i * 3 + 1] = hy; hom[i * 3 + 2] = q;
         if (!(q > PRES))
         {
            ec[i * 2] = -FLT_MAX; // derriere la camera
            continue;
         }
         ec[i * 2] = clamp((0.5f + 0.5f * (x * vp[0] + y * vp[4] + w * vp[8] + vp[12]) / q) * N, -1e4f, 1e4f);
         ec[i * 2 + 1] = clamp((0.5f - 0.5f * (x * vp[1] + y * vp[5] + w * vp[9] + vp[13]) / q) * N, -1e4f, 1e4f);
      }
      const bool bande = c->m_primitiveType == RenderDevice::TRIANGLESTRIP;
      if (!bande && c->m_primitiveType != RenderDevice::TRIANGLELIST)
         return false;
      z = Zone {};
      constexpr float M = 0.08f; // largeur en plus, en cases
      for (unsigned int k = 0; k + 2 < c->m_indicesCount; k += bande ? 1 : 3)
      {
         double px[5], py[5];
         size_t idx[3];
         bool derriere = false;
         for (int j = 0; j < 3; j++)
         {
            size_t i = (size_t)c->m_startIndex + k + j;
            if (ib)
            {
               if (i >= ib->m_epxIndices.size())
                  return false;
               i = ib->m_epxIndices[i];
            }
            if (i >= nv || ec[i * 2] == FLT_MAX)
               return false;
            idx[j] = i;
            derriere |= ec[i * 2] == -FLT_MAX;
            px[j] = ec[i * 2]; py[j] = ec[i * 2 + 1];
         }
         int np = 3;
         if (derriere)
         { // on ne garde que la partie du triangle devant la camera
            np = 0;
            const auto pose = [&](const double hx, const double hy, const double q)
            {
               px[np] = (0.5 + 0.5 * hx / q) * N; py[np] = (0.5 - 0.5 * hy / q) * N; np++;
            };
            for (int j = 0; j < 3; j++)
            {
               const float *const p = &hom[idx[j] * 3], *const o = &hom[idx[j == 2 ? 0 : j + 1] * 3];
               const bool dp = p[2] > PRES, d2 = o[2] > PRES;
               if (dp)
                  pose(p[0], p[1], p[2]);
               if (dp != d2)
               {
                  const double f = ((double)PRES - p[2]) / ((double)o[2] - p[2]);
                  pose(p[0] + f * ((double)o[0] - p[0]), p[1] + f * ((double)o[1] - p[1]), PRES);
               }
            }
            if (np == 0)
               continue;
         }
         double ya = py[0], yb = py[0];
         for (int j = 1; j < np; j++) { ya = min(ya, py[j]); yb = max(yb, py[j]); }
         const auto borne = [](const double v) { return (int)floor(clamp(v, -1000., 1000.)); };
         const int y0 = max(borne(ya - M), (int)b.y0), y1 = min(borne(yb + M), (int)b.y1);
         for (int y = y0; y <= y1; y++)
         {
            const double h0 = y - M, h1 = y + 1 + M;
            double xa = DBL_MAX, xb = -DBL_MAX;
            for (int j = 0; j < np; j++)
            {
               const int j2 = j == np - 1 ? 0 : j + 1;
               if (py[j] >= h0 && py[j] <= h1) { xa = min(xa, px[j]); xb = max(xb, px[j]); }
               for (const double h : { h0, h1 })
                  if ((py[j] < h) != (py[j2] < h))
                  {
                     const double x = px[j] + (px[j2] - px[j]) * (h - py[j]) / (py[j2] - py[j]);
                     xa = min(xa, x); xb = max(xb, x);
                  }
            }
            if (xa > xb)
               continue;
            const int x0 = max(borne(xa - M), (int)b.x0), x1 = min(borne(xb + M), (int)b.x1);
            if (x0 <= x1)
               z.l[y] |= (~0ull >> (63 - (x1 - x0))) << x0;
         }
      }
      return true;
   }

   // Mode performance : dans la scene, une case dont la lumiere varie a peine attend que la somme de ces variations compte.
   // Des que la lumiere se calme, la case est remise exactement a jour. Ce qui lit la scene ne voit que les vrais redessins.
   // L'image finale fait de meme pour la lueur (bloom), presque nulle loin de sa source.
   void Attend(Cible& c, const vector<RenderPass*>& passes, const float seuil)
   {
      if (seuil <= 0.f || c.partagee || !c.valide || c.neuf || m_ordre.empty())
         return;
      for (size_t i = c.premiere; i <= c.derniere; i++)
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
            for (int s = 0; s < m_infos[k].nSources; s++)
               if (&GetCible(m_sources[m_infos[k].source + s].rt) == &c)
                  return; // la scene se relit elle-meme
      for (size_t i = c.premiere; i < c.derniere; i++)
         if (&GetCible(passes[i]->m_rt) != &c)
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               for (int s = 0; s < m_infos[k].nSources; s++)
                  if (&GetCible(m_sources[m_infos[k].source + s].rt) == &c)
                     return; // quelqu'un lit la scene avant sa fin
      for (int q = 0; q < N * N; q++)
      {
         float& a = c.attente[q];
         const float d = c.d[q];
         if (d == 0.f && a == 0.f)
            continue;
         a += d;
         c.calme[q] = d > 0.f ? 0 : c.calme[q] + 1;
         if (a > seuil || c.calme[q] >= 6 + q / N / 4) // par bandes, pour ne pas tout refaire dans la meme image
         {
            c.d[q] = a;
            a = 0.f;
         }
         else
            c.d[q] = 0.f;
      }
   }

   // Changement recu par une passe qui lit une autre image : flous avec leurs vrais poids, sinon maximum du voisinage
   const Champ* Lit(const Source& src, const size_t i, const Cible& vers)
   {
      Cible& o = GetCible(src.rt);
      const bool pendant = o.image == m_image && o.premiere < i;
      if (!o.neuf && (o.image != m_image || (!pendant && o.avant.Vide())))
         return nullptr;
      for (const auto& l : m_lus)
         if (l->rt == src.rt && l->kx == src.kx && l->ky == src.ky && l->type == src.type && l->n == src.n && l->gain == src.gain && (l->passe == i || (pendant && o.derniere < l->passe) || !pendant))
            return l->vide ? nullptr : &l->c;
      m_lus.push_back(std::make_unique<Lu>());
      Lu& l = *m_lus.back();
      l.rt = src.rt; l.kx = src.kx; l.ky = src.ky; l.type = src.type; l.n = src.n; l.gain = src.gain; l.passe = i;
      static thread_local Champ e, tmp;
      if (o.neuf)
         e.fill(ENORME);
      else if (pendant)
         e = o.d;
      else
         for (int k = 0; k < N * N; k++)
            e[k] = ((o.avant.l[k / N] >> (k % N)) & 1) ? ENORME : 0.f;
      if (src.type == L_HALO) // fs_pp_bloom.sc : couleur ramenee sous 1, puis c * 0,1 * c ; pente d'au plus 0,2
         for (float& v : e) v = min(v, 1.f) * 0.2f;
      if (src.kx < 0)
      {
         float m = 0.f;
         for (const float v : e) m = max(m, v);
         l.c.fill(m);
      }
      else if (src.type == L_FLOU_H || src.type == L_FLOU_V)
      {
         const bool h = src.type == L_FLOU_H;
         float part[8] {};
         const int portee = Parts(src.n, (float)(h ? src.rt->GetWidth() : src.rt->GetHeight()) / N, part);
         l.c = e;
         for (int j = 1; j <= portee; j++)
            for (int y = 0; y < N; y++)
               for (int x = 0; x < N; x++)
               {
                  const int a = h ? x - j : y - j, b = h ? x + j : y + j;
                  float v = 0.f;
                  if (a >= 0) v += e[h ? y * N + a : a * N + x];
                  if (b < N) v += e[h ? y * N + b : b * N + x];
                  l.c[y * N + x] += part[j] * v;
               }
      }
      else
      { // maximum du voisinage, une direction puis l'autre
         for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++)
            {
               float v = 0.f;
               for (int k = max(0, x - src.kx); k <= min(N - 1, x + src.kx); k++) v = max(v, e[y * N + k]);
               tmp[y * N + x] = v;
            }
         for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++)
            {
               float v = 0.f;
               for (int k = max(0, y - src.ky); k <= min(N - 1, y + src.ky); k++) v = max(v, tmp[k * N + x]);
               l.c[y * N + x] = v;
            }
      }
      l.vide = true;
      for (float& v : l.c)
      {
         v *= src.gain;
         l.vide &= v == 0.f;
      }
      return l.vide ? nullptr : &l.c;
   }

   // Part maximale qu'un pixel recoit, par le flou, d'une case situee a j cases de lui (poids de fs_pp_blur.sc)
   static int Parts(const int n, const float taille, float part[8])
   {
      struct P { float o, w; };
      static constexpr P f7[] = { { .53473f, .45134f }, { 2.05896f, .04866f } }, f9[] = { { 1.38462f, .31614f }, { 3.23077f, .07025f } }, f11[] = { { .62195f, .32993f }, { 2.27357f, .15722f }, { 4.14706f, .01285f } },
         f13[] = { { 1.41176f, .2969f }, { 3.29412f, .09447f }, { 5.17647f, .01038f } }, f15[] = { { .64417f, .25044f }, { 2.37795f, .19233f }, { 4.2897f, .05095f }, { 6.21493f, .00628f } },
         f19[] = { { .65323f, .19923f }, { 2.42572f, .18937f }, { 4.36847f, .08396f }, { 6.3147f, .02337f }, { 8.26547f, .00408f } },
         f23[] = { { .64851f, .22791f }, { 2.40054f, .19358f }, { 4.32612f, .06543f }, { 6.25954f, .01187f }, { 8.20247f, .00115f }, { 10.15531f, .00006f } },
         f27[] = { { .65275f, .20227f }, { 2.42313f, .19003f }, { 4.36403f, .08192f }, { 6.30877f, .02181f }, { 8.25848f, .00358f }, { 10.21386f, .00036f }, { 12.17512f, .00002f } },
         f39[] = { { .66063f, .13669f }, { 2.46625f, .156f }, { 4.43946f, .10738f }, { 6.41301f, .05971f }, { 8.38706f, .02682f }, { 10.36173f, .00973f }, { 12.33715f, .00285f }, { 14.31341f, .00067f }, { 16.29062f, .00013f }, { 18.26884f, .00002f } };
      std::span<const P> f;
      switch (n)
      {
      case 7: f = f7; break;
      case 9: f = f9; break;
      case 11: f = f11; break;
      case 13: f = f13; break;
      case 15: f = f15; break;
      case 19: f = f19; break;
      case 23: f = f23; break;
      case 27: f = f27; break;
      case 39: f = f39; break;
      default:
         for (int j = 1; j < 8; j++) part[j] = 1.f;
         return 7;
      }
      int portee = 0;
      for (int j = 1; j < 8; j++)
         for (const P& p : f)
            if (p.o + 1.f > (j - 1) * taille) // un texel de filtrage ; la case de depart peut toucher celle d'arrivee
            {
               part[j] += p.w;
               portee = j;
            }
      return portee;
   }

   // Lampe posee a plat : dans chaque case, part maximale de son intensite (fs_light.sc : (1 - distance / portee) ^ puissance)
   static void Eclaire(const RenderCommand* c, const Boite& b, vector<Lampe>& out)
   {
      out.clear();
      const ShaderState* const s = c->m_shaderState;
      const VertexBuffer* const vb = c->m_mb->m_vb.get();
      const float* const m = (const float*)Valeur(s, SHADER_matRotViewProj);
      const float* const cam = (const float*)Valeur(s, SHADER_cameraPosWorld);
      const float* const ce = (const float*)Valeur(s, SHADER_lightCenter_maxRange);
      const float puissance = Reel(s, SHADER_lightColor2_falloff_power, 3);
      const bool plat = m && cam && ce && Bornes(c) && vb->m_epxMax[2] - vb->m_epxMin[2] < 0.01f && puissance > 0.f;
      const float z = plat ? vb->m_epxMin[2] - cam[2] : 0.f;
      for (int y = b.y0; y <= b.y1; y++)
         for (int x = b.x0; x <= b.x1; x++)
         {
            float a = 1.f;
            if (plat)
            {
               float px[4], py[4];
               bool ok = true;
               for (int k = 0; k < 4; k++)
               {
                  const float sx = 2.f * (x + ((k == 1 || k == 2) ? 1.08f : -0.08f)) / N - 1.f, sy = 1.f - 2.f * (y + (k >= 2 ? 1.08f : -0.08f)) / N;
                  const float a1 = m[0] - sx * m[3], b1 = m[4] - sx * m[7], c1 = -((m[8] - sx * m[11]) * z + m[12] - sx * m[15]);
                  const float a2 = m[1] - sy * m[3], b2 = m[5] - sy * m[7], c2 = -((m[9] - sy * m[11]) * z + m[13] - sy * m[15]);
                  const float det = a1 * b2 - a2 * b1;
                  ok &= fabsf(det) > 1e-12f;
                  px[k] = (c1 * b2 - c2 * b1) / det + cam[0] - ce[0];
                  py[k] = (a1 * c2 - a2 * c1) / det + cam[1] - ce[1];
               }
               if (ok)
               {
                  float d2 = FLT_MAX;
                  int plus = 0, moins = 0;
                  for (int k = 0; k < 4; k++)
                  {
                     const int j = (k + 1) & 3;
                     const float ex = px[j] - px[k], ey = py[j] - py[k];
                     (ex * -py[k] - ey * -px[k] >= 0.f ? plus : moins)++;
                     const float u = clamp((-px[k] * ex - py[k] * ey) / max(ex * ex + ey * ey, 1e-12f), 0.f, 1.f);
                     const float qx = px[k] + u * ex, qy = py[k] + u * ey;
                     d2 = min(d2, qx * qx + qy * qy);
                  }
                  if (plus == 0 || moins == 0)
                     d2 = 0.f;
                  const float dz = vb->m_epxMin[2] - ce[2];
                  a = powf(1.f - min(sqrtf(d2 + dz * dz) * ce[3], 1.f), puissance);
               }
            }
            if (a > 0.f)
               out.push_back({ (uint16_t)(y * N + x), a });
         }
   }

   vector<Rect>& Liste()
   {
      if (m_nListes == m_listes.size()) m_listes.emplace_back();
      vector<Rect>& l = m_listes[m_nListes++];
      l.clear();
      return l;
   }

   // Rectangles couvrant les cases a refaire d'un dessin. Ils peuvent deborder la ou il ne dessine rien, jamais ailleurs.
   static void Couvre(const Zone& voulu, const Info& f, vector<Rect>& out, const int w, const int h)
   {
      if (f.boite.Vide())
         return;
      Zone e, permis;
      bool vide = true;
      for (int y = 0; y < N; y++)
      {
         const uint64_t c = y < f.boite.y0 || y > f.boite.y1 ? 0 : f.contour ? f.contour->l[y] : Ligne(f.boite);
         e.l[y] = c & voulu.l[y];
         permis.l[y] = e.l[y] | ~c;
         vide &= e.l[y] == 0;
      }
      if (vide)
         return;
      for (int y = f.boite.y0; y <= f.boite.y1; y++)
         while (e.l[y])
         {
            const int x = std::countr_zero(e.l[y]);
            // Le plus large d'abord, ou le plus haut d'abord : on garde celui qui prend le plus de cases utiles
            Boite m; int mn = -1;
            for (int sens = 0; sens < 2; sens++)
            {
               Boite b { (int8_t)x, (int8_t)y, (int8_t)x, (int8_t)y };
               const auto droite = [&] {
                  uint64_t p = ~0ull;
                  for (int k = b.y0; k <= b.y1; k++) p &= permis.l[k];
                  while (b.x1 < f.boite.x1 && ((p >> (b.x1 + 1)) & 1)) b.x1++;
                  while (b.x0 > f.boite.x0 && ((p >> (b.x0 - 1)) & 1)) b.x0--;
               };
               const auto bas = [&] { const uint64_t g = Zone::Masque(b); while (b.y1 < f.boite.y1 && (permis.l[b.y1 + 1] & g) == g) b.y1++; };
               if (sens == 0) { droite(); bas(); }
               else { bas(); droite(); }
               const uint64_t g = Zone::Masque(b);
               int n = 0;
               for (int k = b.y0; k <= b.y1; k++) n += std::popcount(e.l[k] & g);
               if (n > mn) { mn = n; m = b; }
            }
            const uint64_t g = Zone::Masque(m);
            uint64_t u = 0; int y1 = m.y0;
            for (int k = m.y0; k <= m.y1; k++)
               if (const uint64_t a = e.l[k] & g) { u |= a; y1 = k; }
            m.y1 = (int8_t)y1; m.x0 = (int8_t)std::countr_zero(u); m.x1 = (int8_t)(63 - std::countl_zero(u));
            const uint64_t pris = Zone::Masque(m);
            for (int k = m.y0; k <= m.y1; k++) { e.l[k] &= ~pris; permis.l[k] &= ~pris; }
            if (const Rect p = EnPixels(m, w, h); p.w > 0 && p.h > 0)
               out.push_back(p);
         }
   }

   // Pour chaque dessin de la scene, ses propres rectangles ; les cases en photo sautent leurs premiers dessins
   void Partage(const vector<RenderPass*>& passes, RenderTarget* const rt, Cible& c)
   {
      static const bool avecPhoto = VPin::On("EPX_PHOTO");
      const int w = rt->GetWidth(), h = rt->GetHeight();
      if (avecPhoto && !c.photo)
      {
         c.photo = std::make_unique<Photo>();
         c.photo->rt.reset(rt->Duplicate("EpxPhoto"));
      }
      if (c.photo)
         Suivre(passes, rt, c);
      static const bool redite = VPin::Nombre("EPX_MESURE", 0) == 7;
      if (redite)
         Redite(passes, rt, c);
      Zone actif = c.sale, photo;
      static thread_local vector<std::pair<uint16_t, uint16_t>> reprises;
      reprises.clear();
      if (c.photo)
         for (int y = 0; y < N; y++)
            for (uint64_t l = c.sale.l[y]; l; l &= l - 1)
            {
               const int x = std::countr_zero(l);
               if (const uint16_t d = c.photo->depart[y * N + x]; d > 0 && !SousBille(*c.photo, y * N + x, d))
               {
                  reprises.emplace_back(d, (uint16_t)(y * N + x));
                  actif.l[y] &= ~(1ull << x);
                  photo.l[y] |= 1ull << x;
               }
            }
      std::ranges::sort(reprises);
      m_casesPhoto += reprises.size(); m_casesScene += c.sale.Cases();
      size_t suivante = 0;
      int n = 0;
      for (size_t i = c.premiere; i <= c.derniere; i++)
      {
         if (passes[i]->m_rt != rt)
            continue;
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++, n++)
         {
            RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
            for (; suivante < reprises.size() && reprises[suivante].first <= n; suivante++)
               actif.l[reprises[suivante].second / N] |= 1ull << (reprises[suivante].second % N);
            vector<Rect>& l = Liste();
            if (n == 0)
            {
               Decoupe(actif, l, w, h, 0, 100000);
               if (!photo.Vide())
               {
                  vector<Rect>& lp = Liste();
                  Decoupe(photo, lp, w, h, 0, 100000);
                  cmd->m_epxPhoto = c.photo->rt.get();
                  cmd->m_epxRectsPhoto = &lp;
               }
            }
            else if (!m_infos[k].nul)
               Couvre(actif, m_infos[k], l, w, h);
            cmd->m_epxRects = &l;
            static const bool gros = VPin::Nombre("EPX_MESURE", 0) == 6;
            if (gros)
            {
               auto& g = m_gros[std::to_string(n) + (m_infos[k].vivant ? " vivant " : " fixe ") + (m_infos[k].nul ? "eteinte " : "") + (cmd->IsDrawCommand() && cmd->m_renderState.GetRenderState(RenderState::ALPHABLENDENABLE) != RenderState::RS_FALSE ? "melange " : "opaque ") + (cmd->IsDrawCommand() ? Shader::GetTechniqueName(cmd->m_shaderState->m_technique) : "copie"s) + " i" + std::to_string(cmd->m_indicesCount / 3) + (m_infos[k].contour ? "" : " sans contour") + " lit" + std::to_string(m_infos[k].nSources)];
               g[0] += l.size(); g[1] += l.size() * cmd->m_indicesCount / 3.;
               for (const Rect& q : l) g[2] += (double)q.w * q.h / (w * h);
               if (n > 0 && (m_image % 300) == 0)
               { int nb = 0; for (int q = 0; q < N * N; q++) nb += c.photo && c.photo->bloc[q] == n && ((c.recent.l[q / N] >> (q % N)) & 1); g[3] = nb; }
            }
            if (EpxNoire::Actif())
            {
               EpxNoire::Image& im = EpxNoire::Ici().Cours();
               im.envois += (int)l.size(); im.triangles += (float)l.size() * cmd->m_indicesCount / 3;
               float e = 0.f;
               for (const Rect& q : l) e += (float)q.w * q.h / ((float)w * h);
               im.ecrans += e;
               if (e > 0.01f)
               {
                  const bool melange = cmd->IsDrawCommand() && cmd->m_renderState.GetRenderState(RenderState::ALPHABLENDENABLE) != RenderState::RS_FALSE;
                  const bool plus = melange && cmd->m_renderState.GetRenderState(RenderState::DESTBLEND) == RenderState::ONE;
                  im.couches.push_back({ cmd->m_command == RenderCommand::RC_DRAW_MESH ? cmd->m_mb->m_name : "carre"s, EstLampe(cmd) ? 'L' : plus ? '+' : melange ? 'T' : 'O', m_infos[k].change, m_infos[k].vivant, e });
               }
            }
            m_envois += l.size(); m_triangles += (double)l.size() * cmd->m_indicesCount / 3;
         }
      }
   }

   // Etude : une case a refaire retombe-t-elle sur un etat deja vu ? (majorant : l'etat des images lues n'est pas compte, seulement signale)
   void Redite(const vector<RenderPass*>& passes, const RenderTarget* const rt, const Cible& c)
   {
      static vector<ankerl::unordered_dense::map<uint64_t, uint32_t>> vus(N * N);
      static std::array<uint32_t, N * N> rang {};
      static std::array<double, 6> r {};
      static int images = 0;
      static thread_local std::array<uint64_t, N * N> h;
      static thread_local std::array<uint8_t, N * N> bille;
      h.fill(7); bille.fill(0);
      for (size_t i = c.premiere; i <= c.derniere; i++)
         if (passes[i]->m_rt == rt)
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
            {
               const Info& f = m_infos[k];
               if (f.boite.Vide() || f.nul) continue;
               for (int y = f.boite.y0; y <= f.boite.y1; y++)
                  for (uint64_t l = (f.contour ? f.contour->l[y] : Ligne(f.boite)) & c.sale.l[y]; l; l &= l - 1)
                  {
                     const int q = y * N + std::countr_zero(l);
                     h[q] = Melange(h[q], f.h);
                     bille[q] |= f.bille;
                  }
            }
      for (int y = 0; y < N; y++)
         for (uint64_t l = c.sale.l[y]; l; l &= l - 1)
         {
            const int q = y * N + std::countr_zero(l);
            r[0]++; r[1] += bille[q];
            auto [it, neuf] = vus[q].try_emplace(h[q], ++rang[q]);
            if (!neuf)
            {
               const uint32_t age = rang[q] - it->second;
               r[2]++; r[3] += age <= 16; r[4] += age <= 64; r[5] += age <= 256;
               it->second = rang[q];
            }
         }
      if (++images % 300 == 0)
      {
         PLOGI << "EPX redite : " << r[0] / 300 << " cases refaites par image, " << 100 * r[1] / r[0] << " % avec bille ; deja vues " << 100 * r[2] / r[0] << " %, dans les 16 derniers etats " << 100 * r[3] / r[0] << " %, 64 " << 100 * r[4] / r[0] << " %, 256 " << 100 * r[5] / r[0] << " %";
         r = {};
      }
   }

   // Une bille se dessine-t-elle dans cette case avant le dessin numero n ?
   static bool SousBille(const Photo& ph, const int q, const int n)
   {
      const int x = q % N, y = q / N;
      for (const auto& [rang, b] : ph.billes)
         if (rang < n && x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1)
            return true;
      return false;
   }

   // Que vaut encore la photo de chaque case, et laquelle refaire
   void Suivre(const vector<RenderPass*>& passes, RenderTarget* const rt, Cible& c)
   {
      Photo& ph = *c.photo;
      if (m_photosPerdues)
      {
         ph.etat.fill(0); ph.depart.fill(0); ph.depuis.fill(m_image); ph.voulu.fill(0);
         ph.structure = 0;
      }
      // Premier moment ou quelqu'un copie la scene en cours de route : la photo ne peut pas aller plus loin
      int fin = 0;
      size_t passeFin = c.derniere + 1;
      for (size_t i = c.premiere; i < passeFin; i++)
         if (passes[i]->m_rt != rt)
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               for (int s = 0; s < m_infos[k].nSources; s++)
                  if (m_sources[m_infos[k].source + s].rt == rt)
                     passeFin = i;
      uint64_t st = 7;
      ph.billes.clear();
      for (size_t i = c.premiere; i < passeFin; i++)
         if (passes[i]->m_rt == rt)
         {
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               st = Melange(st, m_infos[k].bille ? 11 : m_infos[k].vivant ? Melange(k - m_debuts[i], m_infos[k].forme) : m_infos[k].h);
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               for (int s = 0; s < m_infos[k].nSources; s++)
               {
                  const Cible& oc = GetCible(m_sources[m_infos[k].source + s].rt);
                  st = Melange(Melange(st, oc.version), oc.generation);
               }
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
               if (m_infos[k].bille && !m_infos[k].boite.Vide())
                  ph.billes.emplace_back(fin + (int)(k - m_debuts[i]), m_infos[k].boite);
            fin += (int)(m_debuts[i + 1] - m_debuts[i]);
         }
      if (st != ph.structure)
      {
         ph.structure = st;
         m_refaits++;
         static thread_local std::array<uint64_t, N * N> cours;
         cours.fill(1);
         ph.depart.fill(0);
         ph.bloc.fill((uint16_t)fin);
         Zone libre; libre.Pleine(); // cases ou aucun dessin vivant n'est encore passe
         int n = 0;
         for (size_t i = c.premiere; i < passeFin; i++)
         {
            if (passes[i]->m_rt != rt)
               continue;
            for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++, n++)
            {
               const Info& f = m_infos[k];
               if (n == 0 || f.boite.Vide() || f.bille)
                  continue;
               uint64_t gen = f.h;
               Zone vivant;
               bool toutVivant = f.vivant;
               for (int s = 0; s < f.nSources && !toutVivant; s++)
               {
                  const Source& src = m_sources[f.source + s];
                  const Cible& o = GetCible(src.rt);
                  gen = Melange(gen, o.generation);
                  if (src.kx < 0) { toutVivant = !o.recent.Vide(); continue; }
                  Zone z = o.recent;
                  z.Elargit(src.kx, src.ky);
                  vivant.Ajoute(z);
               }
               for (int y = f.boite.y0; y <= f.boite.y1; y++)
               {
                  const uint64_t ici = (f.contour ? f.contour->l[y] : Ligne(f.boite)) & libre.l[y], stop = toutVivant ? ici : ici & vivant.l[y];
                  for (uint64_t l = ici; l; l &= l - 1)
                  {
                     const int x = std::countr_zero(l), q = y * N + x;
                     if (cours[q] == ph.etat[q] && cours[q] != 1)
                        ph.depart[q] = (uint16_t)n;
                     if ((stop >> x) & 1)
                        ph.bloc[q] = (uint16_t)n;
                     else
                        cours[q] = Melange(cours[q], gen);
                  }
                  libre.l[y] &= ~stop;
               }
            }
         }
         for (int q = 0; q < N * N; q++)
         {
            if (cours[q] == ph.etat[q] && cours[q] != 1)
               ph.depart[q] = ph.bloc[q];
            if (cours[q] != ph.voulu[q]) { ph.voulu[q] = cours[q]; ph.depuis[q] = m_image; }
         }
      }
      // Refaire les photos utiles, quand rien n'a bouge depuis un moment, quelques cases a la fois
      ph.aFaire = Zone {};
      if ((m_image & 7) != 0)
         return;
      int place = 256;
      for (int y = 0; y < N && place > 0; y++)
         for (uint64_t l = c.recent.l[y]; l && place > 0; l &= l - 1)
         {
            const int q = y * N + std::countr_zero(l);
            if (SousBille(ph, q, ph.bloc[q]))
               continue;
            if (ph.voulu[q] == 1 || ph.voulu[q] == ph.etat[q] || ph.depuis[q] + (ph.depart[q] > 0 ? FENETRE : 16) > m_image)
               continue;
            ph.etat[q] = ph.voulu[q];
            ph.depart[q] = ph.bloc[q];
            ph.aFaire.l[y] |= 1ull << (q % N);
            place--; m_photosFaites++; if (EpxNoire::Actif()) EpxNoire::Ici().Cours().photos++;
         }
   }

   static bool Pleine(const Zone& z) { for (const uint64_t a : z.l) if (a != ~0ull) return false; return true; }

   Cible& GetCible(RenderTarget* const rt)
   {
      Cible& c = m_cibles[rt];
      if (c.numero != rt->m_epxNumero)
      {
         c = Cible {};
         c.numero = rt->m_epxNumero;
         c.neuf = true;
      }
      return c;
   }

   static bool Suite(const RenderPass* p)
   {
      if (p->m_epxSuite)
         return true;
      for (const RenderPass* d : p->m_dependencies)
         if (d->m_rt == p->m_rt)
            return true;
      return false;
   }

   // La cible est-elle remplie en entier par ce premier ordre, d'une façon qui marche aussi par morceaux ?
   static bool Remplit(const RenderCommand* c, const RenderTarget* rt, const bool seule)
   {
      if (c->m_command == RenderCommand::RC_COPY)
         return c->m_copySrcRect.z == -1.f && c->m_copyDstRect.z == -1.f && c->m_copyColor && (c->m_copyDepth || !rt->HasDepth() || seule) && !c->m_copyFrom->IsMSAA();
      return c->IsDrawCommand() && c->m_shader == c->m_rd->m_FBShader && c->m_renderState.GetRenderState(RenderState::ALPHABLENDENABLE) == RenderState::RS_FALSE
         && BoiteDe(c).x0 == 0 && BoiteDe(c).y0 == 0 && BoiteDe(c).x1 == N - 1 && BoiteDe(c).y1 == N - 1;
   }

   static uint64_t Melange(uint64_t h, const uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; return h ^ (h >> 32); }
   static uint64_t Hache(uint64_t h, const uint8_t* p, int n)
   {
      for (; n >= 8; n -= 8, p += 8) { uint64_t v; memcpy(&v, p, 8); h = Melange(h, v); }
      if (n > 0) { uint64_t v = 0; memcpy(&v, p, n); h = Melange(h, v); }
      return h;
   }
   static const uint8_t* Valeur(const ShaderState* s, const ShaderUniforms u) { return s->m_stateOffsets[u] < 0 ? nullptr : s->m_state.data() + s->m_stateOffsets[u]; }
   static const Sampler* Image(const ShaderState* s, const ShaderUniforms u)
   {
      const uint8_t* const p = Valeur(s, u);
      const int pos = p ? (*(const int*)p & 0xFF) : 0;
      return pos > 0 ? s->m_samplers[pos - 1].get() : nullptr;
   }
   static float Reel(const ShaderState* s, const ShaderUniforms u, const int i) { const uint8_t* const p = Valeur(s, u); return p ? ((const float*)p)[i] : 0.f; }

   // Place prise à l'écran, un peu large
   static Boite DeClip(float xa, float xb, float ya, float yb)
   {
      Boite b;
      b.x0 = (int8_t)clamp((int)floorf((0.5f + 0.5f * xa) * N - 0.15f), 0, N);
      b.x1 = (int8_t)clamp((int)floorf((0.5f + 0.5f * xb) * N + 0.15f), -1, N - 1);
      b.y0 = (int8_t)clamp((int)floorf((0.5f - 0.5f * yb) * N - 0.15f), 0, N);
      b.y1 = (int8_t)clamp((int)floorf((0.5f - 0.5f * ya) * N + 0.15f), -1, N - 1);
      if (b.x0 > b.x1 || b.y0 > b.y1)
         b = Boite { 1, 1, 0, 0 };
      return b;
   }

   // Les bornes des sommets valent-elles pour ce dessin ? Des tables ont des sommets inutilises jamais remplis
   static bool Bornes(const RenderCommand* c)
   {
      const VertexBuffer* const vb = c->m_mb->m_vb.get();
      if (!vb->m_epxBornes)
         return false;
      if (!vb->m_epxFou)
         return true;
      const IndexBuffer* const ib = c->m_mb->m_ib.get();
      const size_t nv = vb->m_epxPos.size() / 3;
      if (nv == 0 || (ib && (size_t)c->m_startIndex + c->m_indicesCount > ib->m_epxIndices.size()))
         return false;
      for (size_t k = c->m_startIndex; k < (size_t)c->m_startIndex + c->m_indicesCount; k++)
      {
         const size_t i = ib ? ib->m_epxIndices[k] : k;
         if (i >= nv)
            return false;
         const float* const p = &vb->m_epxPos[i * 3];
         if (!EpxSain(p))
            return false;
      }
      return true;
   }

   static string Premiers(const RenderCommand* c)
   {
      string s;
      const auto& p = c->m_mb->m_vb->m_epxPos;
      if (c->m_mb->m_ib)
         for (int k = 0; k < 6 && c->m_startIndex + k < c->m_mb->m_ib->m_epxIndices.size(); k++)
            if (const size_t i = c->m_mb->m_ib->m_epxIndices[c->m_startIndex + k]; i * 3 + 2 < p.size())
               s += " " + std::to_string(i) + "=" + std::to_string((int)p[i * 3]) + "," + std::to_string((int)p[i * 3 + 1]) + "," + std::to_string((int)p[i * 3 + 2]);
      return s;
   }

   static Boite BoiteDe(const RenderCommand* c)
   {
      const Boite tout;
      if (!c->IsDrawCommand())
         return tout;
      const ShaderState* const s = c->m_shaderState;
      if (c->m_command != RenderCommand::RC_DRAW_MESH)
      {
         if (c->m_shader != c->m_rd->m_FBShader || c->m_command != RenderCommand::RC_DRAW_QUAD_PT)
            return tout;
         const Vertex3D_TexelOnly* const v = (const Vertex3D_TexelOnly*)c->m_vertices;
         float xa = v[0].x, xb = v[0].x, ya = v[0].y, yb = v[0].y;
         for (int i = 1; i < 4; i++) { xa = min(xa, v[i].x); xb = max(xb, v[i].x); ya = min(ya, v[i].y); yb = max(yb, v[i].y); }
         return DeClip(xa, xb, ya, yb);
      }
      const VertexBuffer* const vb = c->m_mb->m_vb.get();
      const uint8_t* const pvp = Valeur(s, SHADER_matRotViewProj);
      const uint8_t* const pcam = Valeur(s, SHADER_cameraPosWorld);
      if (!pvp || !pcam || !Bornes(c) || c->m_shader == c->m_rd->m_FBShader)
         return tout;
      const float* const vp = (const float*)pvp;
      const float* const cam = (const float*)pcam;
      const uint8_t* pm = Valeur(s, c->m_shader == c->m_rd->m_ballShader ? SHADER_orientation : SHADER_matWorld);
      const float* const m = (const float*)pm;
      float xa = FLT_MAX, xb = -FLT_MAX, ya = FLT_MAX, yb = -FLT_MAX;
      for (int i = 0; i < 8; i++)
      {
         float x = (i & 1) ? vb->m_epxMin[0] : vb->m_epxMax[0], y = (i & 2) ? vb->m_epxMin[1] : vb->m_epxMax[1], z = (i & 4) ? vb->m_epxMin[2] : vb->m_epxMax[2];
         if (m)
         {
            const float a = x * m[0] + y * m[4] + z * m[8] + m[12], b = x * m[1] + y * m[5] + z * m[9] + m[13], d = x * m[2] + y * m[6] + z * m[10] + m[14];
            x = a; y = b; z = d;
         }
         x -= cam[0]; y -= cam[1]; z -= cam[2];
         const float w = x * vp[3] + y * vp[7] + z * vp[11] + vp[15];
         if (!(w > 1e-4f))
            return tout;
         const float cx = (x * vp[0] + y * vp[4] + z * vp[8] + vp[12]) / w, cy = (x * vp[1] + y * vp[5] + z * vp[9] + vp[13]) / w;
         xa = min(xa, cx); xb = max(xb, cx); ya = min(ya, cy); yb = max(yb, cy);
      }
      return DeClip(clamp(xa, -4.f, 4.f), clamp(xb, -4.f, 4.f), clamp(ya, -4.f, 4.f), clamp(yb, -4.f, 4.f));
   }

   // De combien la refraction peut deplacer un pixel : la lumiere devie d'au plus l'epaisseur de la piece (fs_basic.sc), projetee a l'ecran
   static void Refraction(const RenderCommand* c, int& kx, int& ky)
   {
      kx = ky = N;
      const ShaderState* const s = c->m_shaderState;
      const VertexBuffer* const vb = c->m_mb ? c->m_mb->m_vb.get() : nullptr;
      const float* const vp = (const float*)Valeur(s, SHADER_matRotViewProj);
      const float* const cam = (const float*)Valeur(s, SHADER_cameraPosWorld);
      const float* const m = (const float*)Valeur(s, SHADER_matWorld);
      if (!vp || !cam || !vb || !Bornes(c))
         return;
      const float t = fabsf(Reel(s, SHADER_refractionTint_thickness, 3));
      const auto norme = [&](const int k) { return sqrtf(vp[k] * vp[k] + vp[4 + k] * vp[4 + k] + vp[8 + k] * vp[8 + k]); };
      float dx = 0, dy = 0;
      for (int i = 0; i < 8; i++)
      {
         float p[3] = { (i & 1) ? vb->m_epxMin[0] : vb->m_epxMax[0], (i & 2) ? vb->m_epxMin[1] : vb->m_epxMax[1], (i & 4) ? vb->m_epxMin[2] : vb->m_epxMax[2] };
         if (m)
         {
            const float a = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], b = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13], d = p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14];
            p[0] = a; p[1] = b; p[2] = d;
         }
         for (int k = 0; k < 3; k++) p[k] -= cam[k];
         const auto clip = [&](const int k) { return p[0] * vp[k] + p[1] * vp[4 + k] + p[2] * vp[8 + k] + vp[12 + k]; };
         const float w = clip(3), wmin = w - t * norme(3);
         if (!(wmin > 1e-4f))
            return;
         dx = max(dx, t * (norme(0) + fabsf(clip(0) / w) * norme(3)) / wmin);
         dy = max(dy, t * (norme(1) + fabsf(clip(1) / w) * norme(3)) / wmin);
      }
      kx = min(N, (int)ceilf(dx * 0.5f * N + 0.15f)); // deux pixels de filtrage en plus
      ky = min(N, (int)ceilf(dy * 0.5f * N + 0.15f));
      static int dit = 0;
      if (dit < 12 && ++dit)
         PLOGI << "EPX refraction : epaisseur " << t << ", deviation au plus " << dx * 50 << " % x " << dy * 50 << " % de l'ecran, marge " << kx << " x " << ky << " cases";
   }

   static bool Utilise(const ShaderState* s, const ShaderUniforms u)
   {
      if (u == SHADER_tex_base_transmission)
      { // fs_basic.sc ne s'en sert que pour les pixels transparents, et si la piece laisse passer la lumiere du dessous
         if (Reel(s, SHADER_fDisableLighting_top_below, 1) >= 1.f)
            return false;
         if (!Valeur(s, SHADER_cBase_Alpha) || Reel(s, SHADER_cBase_Alpha, 3) < 1.f)
            return true;
         const string& nom = Shader::GetTechniqueName(s->m_technique);
         if (nom.find("with_texture") == string::npos)
            return false;
         const Sampler* const t = Image(s, SHADER_tex_base_color);
         return t == nullptr || !t->m_vpinOpaque;
      }
      if (u == SHADER_tex_reflection)
         return Reel(s, SHADER_mirrorNormal_factor, 3) > 0.f;
      if (u == SHADER_tex_refraction || u == SHADER_tex_probe_depth)
         return Reel(s, SHADER_u_basic_shade_mode, 2) != 0.f;
      return true;
   }

   static int Cases(const int pixels, const int taille) { return min(1 + (pixels * N + taille - 1) / max(taille, 1), N); }

   // Mode performance : une lampe attend tout entiere, jamais case par case. Retenue, elle garde partout sa lumiere d'avant : l'image reste celle
   // d'une vraie table dont cette lampe change une ou deux images plus tard, sans bord visible.
   struct Pose { float v[4] {}; uint64_t vu = 0; };
   struct Tenue { std::map<uint64_t, Pose> poses; Zone zone; uint64_t forme = 0, vu = 0; float avant = 0.f, somme = 0.f, ecart = 0.f, force = 1.f; /* part de sa lumiere qui arrive a la case la plus eclairee */ int age = 0, calme = 0; bool retenue = false; };
   std::unordered_map<uint64_t, Tenue> m_tenues;
   std::unordered_set<const RenderCommand*> m_tues;
   static bool EstLampe(const RenderCommand* const cmd)
   {
      return cmd->m_command == RenderCommand::RC_DRAW_MESH && cmd->m_shaderState
         && (cmd->m_shaderState->m_technique == SHADER_TECHNIQUE_bulb_light || (cmd->m_shaderState->m_technique == SHADER_TECHNIQUE_basic_noLight && cmd->m_shader == cmd->m_rd->m_flasherShader));
   }
   static uint64_t CleLampe(const RenderCommand* const cmd) { return Melange(Melange(7, cmd->m_mb->m_vb->m_epxNumero), ((uint64_t)cmd->m_startIndex << 32) | cmd->m_indicesCount); }
   static float* Force(const RenderCommand* const cmd)
   {
      return (float*)const_cast<uint8_t*>(Valeur(cmd->m_shaderState, cmd->m_shaderState->m_technique == SHADER_TECHNIQUE_bulb_light ? SHADER_lightColor_intensity : SHADER_staticColor_Alpha));
   }
   void Retient(const vector<RenderPass*>& passes)
   {
      m_tues.clear();
      if (!EpxPerf::Tient())
         return;
      struct Vue { const RenderCommand* cmd; Tenue* e; Pose* p; float* v; };
      static vector<Vue> vues;
      static vector<Tenue*> file;
      vues.clear();
      file.clear();
      for (const RenderPass* const p : passes)
         for (const RenderCommand* const cmd : p->m_commands)
         {
            float* const v = EstLampe(cmd) ? Force(cmd) : nullptr;
            if (!v)
               continue;
            Tenue& e = m_tenues[CleLampe(cmd)];
            if (e.vu != m_image)
            {
               e.vu = m_image;
               e.ecart = e.somme = 0.f;
            }
            uint64_t k = Melange((uint64_t)p->m_rt, (uint64_t)cmd->m_shaderState->m_technique);
            Pose* q = &e.poses[k];
            while (q->vu == m_image)
               q = &e.poses[++k];
            if (q->vu + 1 != m_image)
               memset(q->v, 0, 16); // elle n'etait pas dessinee
            q->vu = m_image;
            for (int i = 0; i < 3; i++)
            {
               e.ecart = max(e.ecart, fabsf(v[3] * v[i] - q->v[3] * q->v[i]));
               e.somme += v[3] * v[i];
            }
            e.ecart = max(e.ecart, 0.05f * fabsf(v[3] - q->v[3]));
            if (e.zone.Vide())
               e.zone.Ajoute(BoiteDe(cmd));
            vues.push_back({ cmd, &e, q, v });
         }
      Zone pris; // ce qui sera redessine de toute facon
      const auto ajoute = [&](const Zone& z) { for (int y = 0; y < N; y++) pris.l[y] |= z.l[y]; };
      for (auto it = m_tenues.begin(); it != m_tenues.end();)
         if (it->second.vu != m_image)
         {
            ajoute(it->second.zone);
            it = m_tenues.erase(it);
         }
         else
            ++it;
      const Tenue* derniere = nullptr;
      for (const Vue& w : vues)
      {
         Tenue& e = *w.e;
         if (&e == derniere || e.retenue)
            continue;
         derniere = &e;
         e.retenue = true; // deja dans la file
         e.calme = e.somme == e.avant ? e.calme + 1 : 0;
         e.avant = e.somme;
         file.push_back(&e);
      }
      for (Tenue* const e : file)
      {
         e->retenue = e->ecart > 0.f && e->ecart < EpxPerf::Infime() && e->calme < 6; // variation invisible : elle attend d'etre visible ou finie
         if (e->ecart <= 0.f || e->retenue)
            e->ecart = 0.f;
      }
      std::erase_if(file, [](const Tenue* e) { return e->ecart <= 0.f; });
      if (EpxPerf::Apport())
         for (Tenue* const e : file) e->ecart *= e->force; // ce qui compte est la lumiere vraiment ajoutee a l'image, pas le reglage de la lampe
      static uint64_t histo[8] {}, images = 0;
      if (EpxPerf::Part() > 0.f)
      {
         std::sort(file.begin(), file.end(), [](const Tenue* a, const Tenue* b) { return a->age != b->age ? a->age > b->age : a->ecart > b->ecart; });
         const int part = (int)(EpxPerf::Part() * N * N);
         int reste = part;
         for (Tenue* const e : file)
         {
            int neuf = 0;
            for (int y = 0; y < N; y++) neuf += std::popcount(e->zone.l[y] & ~pris.l[y]);
            e->retenue = neuf > reste && (reste < part || EpxPerf::Faible(e->ecart)) && e->age < EpxPerf::Patience(e->ecart); // la premiere passe toujours, sauf une grande lueur a peine visible
            if (e->retenue)
               continue;
            ajoute(e->zone);
            reste -= neuf;
         }
      }
      static const bool dit = VPin::Nombre("EPX_MESURE", 0) == 9;
      for (Tenue* const e : file)
         if (e->retenue) e->age++;
         else
         {
            histo[min(e->age, 7)]++;
            e->age = 0;
         }
      if (dit && ++images % 1200 == 0)
      {
         std::string s;
         for (int k = 0; k < 8; k++) s += std::to_string(k) + ":" + std::to_string(histo[k]) + " ";
         PLOGI << "EPX retard (images:lampes) " << s;
      }
      for (const Vue& w : vues)
      {
         if (!w.e->retenue)
         {
            memcpy(w.p->v, w.v, 16);
            continue;
         }
         if (w.p->v[3] == 0.f && w.p->v[0] == 0.f && w.p->v[1] == 0.f && w.p->v[2] == 0.f)
            m_tues.insert(w.cmd);
         memcpy(w.v, w.p->v, 16);
      }
      for (const Vue& w : vues)
         w.e->retenue = false;
   }

   void Regarde(Cible& c, RenderCommand* const cmd, RenderTarget* const cible)
   {
      cmd->m_epxRects = nullptr;
      cmd->m_epxPhoto = nullptr;
      cmd->m_epxNul = false;
      Info f;
      f.source = m_sources.size();
      if (m_infos.empty())
      {
         m_sources.clear();
         f.source = 0;
      }
      const auto lit = [&](RenderTarget* rt, const int kx, const int ky, const bool copie = false, const Lecture type = L_MARGE, const int n = 0, const float gain = 1.f) { m_sources.push_back({ rt, (int8_t)kx, (int8_t)ky, copie, type, n, gain }); f.nSources++; };
      if (cmd->m_command == RenderCommand::RC_CLEAR)
      {
         cmd->m_epxPlace = { f.boite.x0, f.boite.y0, f.boite.x1, f.boite.y1 };
         m_infos.push_back(f);
         return;
      }
      if (cmd->m_command == RenderCommand::RC_COPY)
      {
         lit(cmd->m_copyFrom, 0, 0, true);
         cmd->m_epxPlace = { f.boite.x0, f.boite.y0, f.boite.x1, f.boite.y1 };
         m_infos.push_back(f);
         return;
      }
      if (!m_tues.empty() && m_tues.contains(cmd))
      { // lampe qui s'allume, retenue : comme si elle etait encore eteinte
         cmd->m_epxNul = true;
         cmd->m_epxPlace = { f.boite.x0, f.boite.y0, f.boite.x1, f.boite.y1 };
         m_infos.push_back(f);
         return;
      }
      f.boite = BoiteDe(cmd);
      m_detail.clear();
      m_rang = (int)c.objets.size() ? (int)(m_infos.size()) : 0;
      const ShaderState* const s = cmd->m_shaderState;
      const RenderDevice* const rd = cmd->m_rd;
      const bool maille = cmd->m_command == RenderCommand::RC_DRAW_MESH, fb = cmd->m_shader == rd->m_FBShader, bille = cmd->m_shader == rd->m_ballShader;
      const ShaderTechniques tech = s->m_technique;
      const bool ombre = Reel(s, SHADER_lightCenter_doShadow, 3) != 0.f || tech == SHADER_TECHNIQUE_bulb_light_with_ball_shadows;
      uint64_t cle = maille ? Melange(Melange(Melange(7, cmd->m_mb->m_vb->m_epxNumero), cmd->m_mb->m_ib ? cmd->m_mb->m_ib->m_epxNumero : 0), ((uint64_t)cmd->m_startIndex << 32) | cmd->m_indicesCount) : 0x51;
      cle = Melange(cle, ((uint64_t)tech << 8) ^ (uint64_t)cmd->m_command);
      uint64_t h = Melange((uint64_t)cmd->m_renderState.m_state, (uint64_t)cmd->m_isTransparent);
      uint32_t r;
      memcpy(&r, &cmd->m_renderState.m_depthBias, 4); h = Melange(h, r);
      memcpy(&r, &cmd->m_depth, 4); h = Melange(h, r);
      if (maille)
         h = Melange(h, cmd->m_mb->m_vb->m_vpinVersion.load());
      else
         h = Hache(h, cmd->m_vertices, 4 * (cmd->m_command == RenderCommand::RC_DRAW_QUAD_PT ? sizeof(Vertex3D_TexelOnly) : sizeof(Vertex3D_NoTex2)));
      if ((bille || tech == SHADER_TECHNIQUE_fb_motionblur) && m_calme < 16)
         h = Melange(h, m_image); // la bille lit l'image d'avant : refaite jusqu'a ce que tout soit immobile depuis 16 images
      float couleur[4] {};
      const bool halo = (EpxPerf::Tient() || EpxPerf::Attente() > 0.f) && tech == SHADER_TECHNIQUE_basic_noLight && cmd->m_shader == cmd->m_rd->m_flasherShader && maille; // flasher : sa force est suivie comme celle d'une lampe
      const Sampler* afficheur = nullptr;
      unsigned int afficheurVersion = 0;
      for (const ShaderUniforms u : cmd->m_shader->m_uniforms[tech])
      {
         if (u == SHADER_layer || (u == SHADER_balls && !ombre) || u == SHADER_tex_ball_playfield)
            continue;
         const uint8_t* const p = Valeur(s, u);
         if (!p)
            continue;
         if (ShaderUniform::coreUniforms[u].type == ShaderUniformType::SUT_Sampler)
         {
            if (!Utilise(s, u))
               continue;
            const Sampler* const t = Image(s, u);
            h = Melange(h, t ? t->m_epxNumero : 0);
            if (t && u == SHADER_displayTex && tech == SHADER_TECHNIQUE_display_DMD_world && cible->IsBackBuffer())
            {
               afficheur = t;
               afficheurVersion = t->m_vpinVersion.load();
               h = Melange(h, (uint32_t)(*(const int*)p >> 8));
               continue;
            }
            h = Melange(h, ((uint64_t)(t ? t->m_vpinVersion.load() : 0) << 32) | (uint32_t)(*(const int*)p >> 8));
            if (t && t->m_epxCible && t->m_epxCible != cible)
            {
               int kx = 1, ky = 1;
               if (fb)
               {
                  const int v = Rayon(tech, t->GetWidth(), t->GetHeight(), kx, ky);
                  if (v == 0 && t->GetWidth() == cible->GetWidth() && t->GetHeight() == cible->GetHeight())
                     kx = ky = 0; // meme taille : chaque pixel lit le sien
                  if (v == 2000)
                     lit(t->m_epxCible, 1, 1, false, L_HALO, 0, Reel(s, SHADER_w_h_height, 2));
                  else if (v != 0 && abs(v) < 100)
                     lit(t->m_epxCible, kx, ky, false, v > 0 ? L_FLOU_H : L_FLOU_V, abs(v));
                  else
                     lit(t->m_epxCible, kx, ky);
                  continue;
               }
               else if (u == SHADER_tex_refraction || u == SHADER_tex_probe_depth)
                  Refraction(cmd, kx, ky);
               else if (u == SHADER_tex_reflection)
                  kx = ky = 2;
               else if (u != SHADER_tex_base_transmission)
                  kx = -1;
               lit(t->m_epxCible, kx, ky);
            }
            continue;
         }
         if ((tech == SHADER_TECHNIQUE_bulb_light && u == SHADER_lightColor_intensity) || (halo && u == SHADER_staticColor_Alpha))
         {
            memcpy(couleur, p, 16);
            continue;
         }
         h = Hache(h, p, ShaderUniform::coreUniforms[u].stateSize);
         static const bool dis5 = VPin::Nombre("EPX_MESURE", 0) == 5 || VPin::Nombre("EPX_MESURE", 0) == 8;
         if (dis5)
            m_detail[u] = Hache(1, p, ShaderUniform::coreUniforms[u].stateSize);
      }
      const uint64_t fixe = h;
      if (afficheur)
         h = Melange(h, afficheurVersion);
      if (tech == SHADER_TECHNIQUE_bulb_light || halo)
         h = Hache(h, (const uint8_t*)couleur, 16);
      const uint8_t* const po = bille ? Valeur(s, SHADER_orientation) : nullptr;
      const uint64_t pos = po ? Hache(1, po, 64) : 0;
      // Suivi
      Objet* o = &c.objets[cle];
      while (o->vu == m_image)
         o = &c.objets[++cle];
      if (maille && !bille && !f.boite.Vide())
      {
         uint64_t forme = Melange(cle, cmd->m_mb->m_vb->m_vpinVersion.load());
         if (cmd->m_mb->m_ib)
            forme = Melange(forme, cmd->m_mb->m_ib->m_epxVersion);
         for (const ShaderUniforms u : { SHADER_matRotViewProj, SHADER_cameraPosWorld, SHADER_matWorld })
            if (const uint8_t* const p = Valeur(s, u))
               forme = Hache(forme, p, ShaderUniform::coreUniforms[u].stateSize);
         f.memeForme = o->contourDe == forme;
         if (!f.memeForme)
         {
            o->contourDe = forme;
            o->contourPret = 0;
         }
         // Calcule quand la piece ne bouge plus, quelques-uns par image
         static const bool contours = VPin::On("EPX_CONTOUR");
         if (contours && o->contourPret == 0 && f.memeForme && m_travail > 0)
         {
            m_travail -= (int)(cmd->m_indicesCount + cmd->m_mb->m_vb->m_epxPos.size() / 3);
            if (!o->contour)
               o->contour = std::make_unique<Zone>();
            o->contourPret = Contour(cmd, f.boite, *o->contour) ? 1 : 2;
            static const bool dit = VPin::Nombre("EPX_MESURE", 0) == 8;
            if (dit && (o->contourPret == 2 || f.boite.x1 - f.boite.x0 >= N - 2))
               PLOGI << "EPX contour " << cmd->m_mb->m_name << " : " << (o->contourPret == 2 ? "impossible" : "reussi") << ", " << o->contour->Cases() << " cases";
         }
         if (o->contourPret == 1)
            f.contour = o->contour.get();
      }
      if (tech == SHADER_TECHNIQUE_bulb_light && !f.boite.Vide())
      {
         // Eteinte, une lampe n'ajoute rien ; hors de sa portee non plus : la formule y vaut exactement zero
         if (f.contour)
         {
            const uint64_t de = Melange(fixe, o->contourDe);
            if (o->porteeDe != de)
            {
               o->porteeDe = de;
               if (!o->cases) o->cases = std::make_unique<vector<Lampe>>();
               if (!o->portee) o->portee = std::make_unique<Zone>();
               Eclaire(cmd, f.boite, *o->cases);
               const size_t nEcl = o->cases->size();
               std::erase_if(*o->cases, [&](const Lampe& l) { return !((f.contour->l[l.c / N] >> (l.c % N)) & 1); });
               o->casesDe = Melange(fixe, o->contourPret);
               *o->portee = Zone {};
               for (const Lampe& l : *o->cases) o->portee->l[l.c / N] |= 1ull << (l.c % N);
               static int vides = 0;
               if (o->cases->empty() && vides++ < 40)
               {
                  const float* const ce = (const float*)Valeur(s, SHADER_lightCenter_maxRange);
                  PLOGI << "EPX vide " << m_image << " " << cmd->m_mb->m_name << " eclaire " << nEcl << " contour " << f.contour->Cases() << " de " << de << " boite " << (int)f.boite.x0 << "," << (int)f.boite.y0 << "," << (int)f.boite.x1 << "," << (int)f.boite.y1 << " ce " << ce[0] << "," << ce[1] << "," << ce[2] << "," << ce[3] << " p " << Reel(s, SHADER_lightColor2_falloff_power, 3) << " i " << Reel(s, SHADER_lightColor_intensity, 3);
               }
            }
            f.contour = o->portee.get();
            f.memeForme &= o->fixe == fixe;
         }
         float i = 0.f;
         for (int k = 0; k < 3; k++) i = max(i, max(fabsf(couleur[3] * couleur[k]), fabsf(couleur[3] * Reel(s, SHADER_lightColor2_falloff_power, k))));
         static const bool actif = VPin::On("EPX_LAMPES");
         f.nul = actif && i == 0.f;
      }
      static const bool enq = VPin::Nombre("EPX_ENQUETE", 0) > 0;
      if (enq && tech == SHADER_TECHNIQUE_bulb_light && !f.boite.Vide())
      {
         vector<Lampe> v;
         Eclaire(cmd, f.boite, v);
         const float* const ce = (const float*)Valeur(s, SHADER_lightCenter_maxRange);
         const auto vb = cmd->m_mb->m_vb;
         f.dit = " " + cmd->m_mb->m_name + " vrai" + std::to_string(o->contour ? o->contour->Cases() : -1) + " pret" + std::to_string(o->contourPret) + " portee" + std::to_string(o->portee ? o->portee->Cases() : -1) + " eclaire" + std::to_string(v.size()) + " z" + std::to_string(vb->m_epxMin[2]) + "/" + std::to_string(vb->m_epxMax[2]) + " x" + std::to_string(vb->m_epxMin[0]) + "/" + std::to_string(vb->m_epxMax[0]) + " y" + std::to_string(vb->m_epxMin[1]) + "/" + std::to_string(vb->m_epxMax[1]) + " centre " + std::to_string(ce[0]) + "," + std::to_string(ce[1]) + "," + std::to_string(ce[2]) + " portee " + std::to_string(1.f / ce[3]) + " version" + std::to_string(vb->m_vpinVersion.load()) + " n" + std::to_string(vb->m_epxPos.size() / 3) + " i" + std::to_string(cmd->m_mb->m_ib->m_epxIndices.size()) + "/" + std::to_string(cmd->m_startIndex) + Premiers(cmd);
      }
      // Etude : EPX_SANS=technique[/nombre de lectures] retire ces dessins, pour connaitre leur prix (l'image devient fausse)
      static const string sans = getenv("EPX_SANS") ? getenv("EPX_SANS") : "";
      if (!sans.empty() && c.scene && (sans == "tout" || sans == (cmd->m_renderState.GetRenderState(RenderState::ALPHABLENDENABLE) != RenderState::RS_FALSE ? "melange" : "opaque") || sans == "lit" + std::to_string(f.nSources) || sans == Shader::GetTechniqueName(tech) || sans == Shader::GetTechniqueName(tech) + "/"s + std::to_string(f.nSources)))
         f.nul = true;
      cmd->m_epxNul = f.nul;
      // Deux dessins identiques qui echangent leur place peuvent changer l'image : celui qui recule est refait
      const bool recule = o->vu != 0 && o->rang < c.rangAvant;
      c.rangAvant = max(c.rangAvant, o->vu != 0 ? o->rang : 0);
      o->rang = ++c.rang;
      if (recule && o->empreinte == h)
      {
         f.change = true;
         f.ancienne = o->boite;
         m_reculs++;
      }
      if (o->empreinte != h)
      {
         f.change = true;
         if (o->vu != 0 || c.age > 200)
            o->change = m_image; // une lampe eteinte n'est pas dessinee : celle qui apparait est vivante aussi
         f.ancienne = o->vu != 0 ? o->boite : f.boite;
         if (afficheur)
         { // seuls des points de l'afficheur ont change
            if (!o->points)
               o->points = std::make_unique<Zone>();
            if (o->vu != 0 && o->pointsDe == fixe && Points(cmd, *afficheur, o->pointsVersion, afficheurVersion, cible, *o->points))
               f.points = o->points.get();
            o->pointsDe = fixe;
            o->pointsVersion = afficheurVersion;
         }
         if (tech == SHADER_TECHNIQUE_bulb_light && o->vu != 0 && o->fixe == fixe && !f.boite.Vide())
         { // seule l'intensite de la lampe a change : on sait de combien au plus, case par case
            const uint64_t de = Melange(fixe, o->contourPret);
            if (!o->cases || o->casesDe != de)
            {
               if (!o->cases)
                  o->cases = std::make_unique<vector<Lampe>>();
               Eclaire(cmd, f.boite, *o->cases);
               if (f.contour && o->contour)
                  std::erase_if(*o->cases, [&](const Lampe& l) { return !((o->contour->l[l.c / N] >> (l.c % N)) & 1); });
               o->casesDe = de;
            }
            for (int k = 0; k < 3; k++)
               f.lampe = max(f.lampe, max(fabsf(couleur[3] * couleur[k] - o->couleur[3] * o->couleur[k]), fabsf((couleur[3] - o->couleur[3]) * Reel(s, SHADER_lightColor2_falloff_power, k))));
            f.lampe = max(f.lampe * 1.001f, 1e-9f);
            f.cases = o->cases.get();
         }
         if (halo && o->vu != 0 && o->fixe == fixe && !f.boite.Vide() && f.memeForme)
         { // fs_flasher.sc : couleur * force * image, l'image valant au plus 1 ; sans addition, la force efface aussi le fond
            const uint64_t de = Melange(Melange(o->contourDe, o->contourPret), Melange(77, ((uint64_t)(uint8_t)f.boite.x0 << 24) | ((uint64_t)(uint8_t)f.boite.y0 << 16) | ((uint64_t)(uint8_t)f.boite.x1 << 8) | (uint8_t)f.boite.y1));
            if (!o->cases || o->casesDe != de)
            {
               if (!o->cases)
                  o->cases = std::make_unique<vector<Lampe>>();
               o->cases->clear();
               for (int y = f.boite.y0; y <= f.boite.y1; y++)
                  for (uint64_t l = f.contour ? f.contour->l[y] : Ligne(f.boite); l; l &= l - 1)
                     o->cases->push_back({ (decltype(Lampe::c))(y * N + std::countr_zero(l)), 1.f });
               o->casesDe = de;
            }
            for (int k = 0; k < 3; k++)
               f.lampe = max(f.lampe, fabsf(couleur[3] * couleur[k] - o->couleur[3] * o->couleur[k]));
            if (Reel(s, SHADER_alphaTestValueAB_filterMode_addBlend, 3) == 0.f)
               f.lampe += fabsf(couleur[3] - o->couleur[3]);
            f.lampe = max(f.lampe * EpxPerf::HALO, 1e-9f); // calcul serre, contrairement a celui des lampes : on attend moins
            f.cases = o->cases.get();
         }
         o->fixe = fixe;
         // EPX_LAMPE=debut du nom : chaque changement de cette lampe
         static const string lampe = getenv("EPX_LAMPE") ? getenv("EPX_LAMPE") : "";
         if (!lampe.empty() && tech == SHADER_TECHNIQUE_bulb_light && cmd->m_mb->m_name.starts_with(lampe))
            PLOGI << "EPX lampe " << m_image << " " << cible->m_name << " " << cmd->m_mb->m_name << " " << o->couleur[3] << " -> " << couleur[3];
         const float avantNoire = o->couleur[3];
         memcpy(o->couleur, couleur, 16);
         o->empreinte = h;
         m_changes++;
         if (EpxNoire::Actif())
         {
            const bool lampe = tech == SHADER_TECHNIQUE_bulb_light || halo;
            EpxNoire::Image& im = EpxNoire::Ici().Cours();
            (lampe ? im.lampes : im.autres)++;
            im.changes.push_back({ maille ? cmd->m_mb->m_name : string(Shader::GetTechniqueName(tech)), cible->m_name, lampe ? "lampe" : bille ? "bille" : afficheur ? "afficheur" : "piece", avantNoire, couleur[3],
               f.boite.Vide() ? 0 : f.contour ? f.contour->Cases() : (f.boite.x1 - f.boite.x0 + 1) * (f.boite.y1 - f.boite.y0 + 1) });
            if (f.lampe > 0.f && f.cases)
               for (const Lampe& l : *f.cases)
               {
                  im.changes.back().apport = max(im.changes.back().apport, f.lampe * l.a);
                  im.changes.back().visibles += f.lampe * l.a > 0.002f;
               }
         }
         static const bool dis = VPin::Nombre("EPX_MESURE", 0) == 5;
         // EPX_MESURE=8 : qui a change, pourquoi, et la surface que cela salit
         static const bool dis8 = VPin::Nombre("EPX_MESURE", 0) == 8;
         if (dis8)
         {
            f.dit = cible->m_name + " " + Shader::GetTechniqueName(tech) + " " + (maille ? cmd->m_mb->m_name : "carre"s) + " i" + std::to_string(cmd->m_indicesCount) + (o->vu == 0 ? " nouveau" : "") + " :";
            if (o->vu != 0)
               for (const auto& [u, v] : m_detail)
                  if (auto it = o->detail.find(u); it == o->detail.end() || it->second != v)
                     f.dit += " "s + string(ShaderUniform::coreUniforms[u].name);
         }
         if (dis && !bille && o->vu)
         {
            string quoi;
            for (const auto& [u, v] : m_detail)
               if (auto it = o->detail.find(u); it == o->detail.end() || it->second != v)
                  quoi += string(ShaderUniform::coreUniforms[u].name) + " ";
            const RenderState& rs = cmd->m_renderState;
            const int px = (f.boite.x1 - f.boite.x0 + 1) * (f.boite.y1 - f.boite.y0 + 1);
            auto& q = m_quoi[cible->m_name + " " + Shader::GetTechniqueName(tech) + (cmd->m_isTransparent ? " transp" : " opaque") + " melange" + std::to_string(rs.GetRenderState(RenderState::ALPHABLENDENABLE)) + " src" + std::to_string(rs.GetRenderState(RenderState::SRCBLEND)) + " dst"
               + std::to_string(rs.GetRenderState(RenderState::DESTBLEND)) + " op" + std::to_string(rs.GetRenderState(RenderState::BLENDOP)) + " z" + std::to_string(rs.GetRenderState(RenderState::ZWRITEENABLE)) + " : " + quoi];
            q[0]++; q[1] += px; q[2] += m_rang;
         }
         m_bouge |= !bille && tech != SHADER_TECHNIQUE_fb_motionblur && !f.boite.Vide() && !cible->IsBackBuffer();
         m_bouge |= bille && o->position != pos;
      }
      o->position = pos;
      if (!m_detail.empty())
         o->detail = m_detail;
      o->boite = f.boite;
      o->vu = m_image;
      f.bille = bille;
      f.forme = f.contour ? Melange(Melange(o->contourDe, o->porteeDe), 3) : Melange(5, ((uint64_t)(uint8_t)f.boite.x0 << 24) | ((uint64_t)(uint8_t)f.boite.y0 << 16) | ((uint64_t)(uint8_t)f.boite.x1 << 8) | (uint8_t)f.boite.y1);
      if (c.scene && EpxPerf::Tient() && EstLampe(cmd))
         if (Tenue& e = m_tenues[CleLampe(cmd)]; e.forme != f.forme)
         {
            e.forme = f.forme;
            e.zone = Zone {};
            if (f.contour) e.zone = *f.contour;
            else e.zone.Ajoute(f.boite);
            e.force = 1.f;
            if (tech == SHADER_TECHNIQUE_bulb_light && o->cases && !o->cases->empty())
            {
               e.force = 0.f;
               for (const Lampe& l : *o->cases) e.force = max(e.force, l.a);
            }
         }
      f.vivant = bille || (o->change != 0 && o->change + FENETRE > m_image);
      f.h = Melange(Melange(h, cle), Melange(o->contourDe, o->contourPret));
      cmd->m_epxPlace = { f.boite.x0, f.boite.y0, f.boite.x1, f.boite.y1 };
      m_infos.push_back(f);
   }

   // Afficheur a points : cases de l'ecran ou se voient les points changes. fs_display.sc additionne, pour chaque pixel, les points jusqu'a deux rangs autour du sien
   static bool Points(const RenderCommand* const cmd, const Sampler& t, const unsigned int de, const unsigned int a, const RenderTarget* const cible, Zone& z)
   {
      static const bool actif = VPin::On("EPX_POINTS");
      static const int halo = VPin::Nombre("EPX_SABOTE", 0) == 2 ? 0 : 2;
      static vector<uint8_t> pts;
      z = Zone {};
      const ShaderState* const s = cmd->m_shaderState;
      const float* const vp = (const float*)Valeur(s, SHADER_matRotViewProj);
      const float* const cam = (const float*)Valeur(s, SHADER_cameraPosWorld);
      const float* const m = (const float*)Valeur(s, SHADER_matWorld);
      const float* const bord = (const float*)Valeur(s, SHADER_glassPad);
      const int W = t.GetWidth(), H = t.GetHeight();
      if (!actif || !vp || !cam || !bord || cmd->m_command != RenderCommand::RC_DRAW_QUAD_PNT || !t.EpxPoints(de, a, pts) || pts.size() != (size_t)W * H)
         return false;
      const Vertex3D_NoTex2* const v = (const Vertex3D_NoTex2*)cmd->m_vertices;
      float px[2], py[2]; // place a l'ecran (0 a 1) des bords tu = 0, tu = 1, tv = 0, tv = 1
      bool ax[2] {}, ay[2] {};
      for (int i = 0; i < 4; i++)
      {
         float x = v[i].x, y = v[i].y, w = v[i].z;
         if (m)
         {
            const float q = x * m[0] + y * m[4] + w * m[8] + m[12], b = x * m[1] + y * m[5] + w * m[9] + m[13], d = x * m[2] + y * m[6] + w * m[10] + m[14];
            x = q; y = b; w = d;
         }
         x -= cam[0]; y -= cam[1]; w -= cam[2];
         const float k = x * vp[3] + y * vp[7] + w * vp[11] + vp[15];
         if (fabsf(k - 1.f) > 1e-6f || (v[i].tu != 0.f && v[i].tu != 1.f) || (v[i].tv != 0.f && v[i].tv != 1.f))
            return false;
         const float ex = 0.5f + 0.5f * (x * vp[0] + y * vp[4] + w * vp[8] + vp[12]), ey = 0.5f - 0.5f * (x * vp[1] + y * vp[5] + w * vp[9] + vp[13]);
         const int u = v[i].tu != 0.f, t2 = v[i].tv != 0.f;
         if ((ax[u] && fabsf(px[u] - ex) > 1e-5f) || (ay[t2] && fabsf(py[t2] - ey) > 1e-5f))
            return false; // incline
         px[u] = ex; py[t2] = ey; ax[u] = ay[t2] = true;
      }
      if (!ax[0] || !ax[1] || !ay[0] || !ay[1])
         return false;
      // Pour chaque colonne et chaque ligne de points, les cases qu'elle peut toucher (un pixel et demi de marge)
      const auto cases = [&](const int n, const float b0, const float b1, const float e0, const float e1, const int taille, const int i, int& c0, int& c1)
      {
         const float u0 = ((float)(i - halo) / n + b0) / (1.f + b0 + b1), u1 = ((float)(i + 1 + halo) / n + b0) / (1.f + b0 + b1);
         const float p0 = e0 + (e1 - e0) * u0, p1 = e0 + (e1 - e0) * u1, marge = halo == 0 ? 0.f : 1.5f / taille;
         c0 = clamp((int)floorf((min(p0, p1) - marge) * N), 0, N - 1);
         c1 = clamp((int)floorf((max(p0, p1) + marge) * N), 0, N - 1);
      };
      static vector<uint64_t> colonnes;
      colonnes.resize(W);
      for (int x = 0; x < W; x++)
      {
         int c0, c1;
         cases(W, bord[0], bord[1], px[0], px[1], cible->GetWidth(), x, c0, c1);
         colonnes[x] = (~0ull >> (63 - (c1 - c0))) << c0;
      }
      bool un = false;
      for (int y = 0; y < H; y++)
      {
         uint64_t l = 0;
         for (int x = 0; x < W; x++)
            if (pts[(size_t)y * W + x])
               l |= colonnes[x];
         if (l == 0)
            continue;
         un = true;
         int c0, c1;
         cases(H, bord[2], bord[3], py[0], py[1], cible->GetHeight(), y, c0, c1);
         for (int c = c0; c <= c1; c++)
            z.l[c] |= l;
      }
      return un;
   }

   static int Rayon(const ShaderTechniques t, const int w, const int h, int& kx, int& ky)
   {
      static ankerl::unordered_dense::map<int, int> connus; // > 0 : flou horizontal de n points, < 0 : vertical, 0 : lecture sur place, 1000 : partout
      auto it = connus.find((int)t);
      if (it == connus.end())
      {
         const string nom = Shader::GetTechniqueName(t);
         int v = 1000;
         if (const size_t p = nom.find("blur_horiz"); p != string::npos)
            v = atoi(nom.c_str() + p + 10);
         else if (const size_t p2 = nom.find("blur_vert"); p2 != string::npos)
            v = -atoi(nom.c_str() + p2 + 9);
         else if (nom.find("tonemap") != string::npos || nom.find("fb_mirror") != string::npos || nom.find("fb_copy") != string::npos || false
            || nom.find("CAS") != string::npos || nom.find("FXAA") != string::npos || nom.find("NFAA") != string::npos)
            v = 0;
         else if (nom.find("fb_bloom") != string::npos)
            v = 2000;
         else if (nom.find("SMAA") != string::npos || nom.find("DLAA") != string::npos)
            v = 500;
         it = connus.emplace((int)t, v).first;
      }
      const int v = it->second;
      if (v == 1000) kx = -1;
      else if (v == 500) kx = ky = 4;
      else if (v > 0) { kx = Cases(v / 2 + 1, w); ky = 0; }
      else if (v < 0) { kx = 0; ky = Cases(-v / 2 + 1, h); }
      else kx = ky = 1;
      return v;
   }

   static Rect EnPixels(const Boite& r, const int w, const int h)
   {
      const int x0 = r.x0 * w / N, y0 = r.y0 * h / N, x1 = (r.x1 + 1) * w / N, y1 = (r.y1 + 1) * h / N;
      return { r, (uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - x0), (uint16_t)(y1 - y0) };
   }

   // Zone -> quelques rectangles sans recouvrement
   static void Decoupe(Zone z, vector<Rect>& out, const int w, const int h, const int perteMax = 5, const size_t nMax = 14)
   {
      static thread_local vector<Boite> b;
      b.clear();
      for (int y = 0; y < N; y++)
         while (z.l[y])
         {
            Boite r;
            r.x0 = (int8_t)std::countr_zero(z.l[y]);
            const uint64_t suite = ~(z.l[y] >> r.x0);
            r.x1 = (int8_t)(r.x0 + min(suite == 0 ? 64 : std::countr_zero(suite), N - r.x0) - 1);
            r.y0 = r.y1 = (int8_t)y;
            const uint64_t m = Zone::Masque(r);
            while (r.y1 + 1 < N && (z.l[r.y1 + 1] & m) == m)
               r.y1++;
            for (int k = r.y0; k <= r.y1; k++)
               z.l[k] &= ~m;
            b.push_back(r);
         }
      // Fusionner deux rectangles s'ils perdent peu ; toujours, tant qu'il y en a trop
      const auto aire = [](const Boite& r) { return (r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1); };
      const auto union2 = [](const Boite& p, const Boite& q) { return Boite { min(p.x0, q.x0), min(p.y0, q.y0), max(p.x1, q.x1), max(p.y1, q.y1) }; };
      if (perteMax > 0 || b.size() > nMax)
      {
         // Chacun garde son meilleur partenaire : seuls ceux touches par une fusion sont recalcules
         static thread_local vector<std::pair<int, int>> mieux; // perte, partenaire
         static thread_local vector<uint8_t> vivant;
         const int nb = (int)b.size();
         mieux.assign(nb, {}); vivant.assign(nb, 1);
         const auto cherche = [&](const int i) {
            mieux[i] = { INT_MAX, -1 };
            for (int j = 0; j < nb; j++)
               if (j != i && vivant[j])
                  if (const int perte = aire(union2(b[i], b[j])) - aire(b[i]) - aire(b[j]); perte < mieux[i].first) mieux[i] = { perte, j };
         };
         for (int i = 0; i < nb; i++) cherche(i);
         size_t reste = b.size();
         while (reste > 1)
         {
            int m = -1;
            for (int i = 0; i < nb; i++)
               if (vivant[i] && (m < 0 || mieux[i].first < mieux[m].first)) m = i;
            if (mieux[m].second < 0 || mieux[m].first > (reste > nMax ? INT_MAX - 1 : perteMax))
               break;
            b[m] = union2(b[m], b[mieux[m].second]);
            vivant[mieux[m].second] = 0; reste--;
            for (bool encore = true; encore;) // le nouveau rectangle avale tout ce qu'il touche
            {
               encore = false;
               for (int j = 0; j < nb; j++)
                  if (j != m && vivant[j] && b[j].Touche(b[m]))
                  {
                     b[m] = union2(b[m], b[j]);
                     vivant[j] = 0; reste--;
                     encore = true;
                  }
            }
            for (int i = 0; i < nb; i++)
               if (vivant[i])
               {
                  if (i == m || !vivant[mieux[i].second < 0 ? i : mieux[i].second] || mieux[i].second == m)
                     cherche(i);
                  else if (const int perte = aire(union2(b[i], b[m])) - aire(b[i]) - aire(b[m]); perte < mieux[i].first)
                     mieux[i] = { perte, m };
               }
         }
         size_t k = 0;
         for (int i = 0; i < nb; i++) if (vivant[i]) b[k++] = b[i];
         b.resize(k);
      }
      for (const Boite& r : b)
      {
         const Rect p = EnPixels(r, w, h);
         if (p.w > 0 && p.h > 0)
            out.push_back(p);
      }
   }

   static size_t OctetsPixel(const bgfx::TextureFormat::Enum f)
   {
      bgfx::TextureInfo ti;
      bgfx::calcTextureSize(ti, 64, 64, 1, false, false, 1, f);
      return ti.storageSize / 4096;
   }

   // Octets deplaces par image, sans compression ni cache. Copies et rectangles plein ecran : exact. Maillages : majorant (leur boite a l'ecran).
   void Octets(const vector<RenderPass*>& passes)
   {
      for (size_t i = 0; i < passes.size(); i++)
      {
         const Mode mode = m_mode[i];
         if (mode == M_SAUTE)
            continue;
         RenderTarget* const rt = passes[i]->m_rt;
         const Cible& c = GetCible(rt);
         const double plein = (double)rt->GetWidth() * rt->GetHeight();
         const size_t bc = OctetsPixel(rt->GetCoreColorFormat()), bz = rt->HasDepth() ? 4 : 0;
         string nom = passes[i]->m_name + " -> " + rt->m_name;
         std::erase_if(nom, [](char ch) { return ch >= '0' && ch <= '9'; });
         auto& [exact, majorant] = m_octets[nom];
         for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
         {
            const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
            const Info& f = m_infos[k];
            double px = 0;
            const auto cases = [](const Boite& a, const Boite& b) { return a.Touche(b) ? (double)(min(a.x1, b.x1) - max(a.x0, b.x0) + 1) * (min(a.y1, b.y1) - max(a.y0, b.y0) + 1) : 0.; };
            if (mode == M_ZONES)
               for (const Rect& r : c.rects) px += cases(r.b, f.boite);
            else if (!f.boite.Vide())
               px = cases(f.boite, Boite {});
            px *= plein / (N * N);
            if (cmd->m_command == RenderCommand::RC_COPY)
               exact += 2 * px * (bc + (cmd->m_copyDepth ? bz : 0));
            else if (cmd->m_command != RenderCommand::RC_CLEAR)
            {
               double lu = 0;
               for (int s = 0; s < f.nSources; s++)
                  if (RenderTarget* const o = m_sources[f.source + s].rt; o->EpxTexture().idx != bgfx::kInvalidHandle)
                     lu += min(1., (double)o->GetWidth() * o->GetHeight() / plein) * OctetsPixel(o->GetCoreColorFormat());
               (cmd->m_shader == cmd->m_rd->m_FBShader ? exact : majorant) += px * (bc + lu + (cmd->m_shader == cmd->m_rd->m_FBShader ? 0 : bz));
            }
         }
      }
      if (++m_nOctets < 600)
         return;
      double te = 0, tm = 0;
      for (const auto& [nom, o] : m_octets)
      {
         te += o.first; tm += o.second;
         PLOGI << "EPX octets " << o.first / m_nOctets / 1e6 << " Mo exacts + " << o.second / m_nOctets / 1e6 << " Mo au plus  " << nom;
      }
      PLOGI << "EPX octets TOTAL " << te / m_nOctets / 1e6 << " Mo exacts + " << tm / m_nOctets / 1e6 << " Mo au plus par image";
      m_octets.clear(); m_nOctets = 0;
   }

   // Etude : par case refaite, dessins fixes et vivants (change depuis moins de 60 images), et blocs de fixes entre deux vivants
   void Etude(const vector<RenderPass*>& passes)
   {
      static ankerl::unordered_dense::map<const RenderCommand*, uint64_t> rien;
      const Cible* c = nullptr;
      std::array<float, N * N> fixes {}, vivants {}, blocs {}, avant {};
      std::array<uint8_t, N * N> dernier {};
      double tri = 0, triFixe = 0, envois = 0, envoisFixes = 0;
      for (size_t i = 0; i < passes.size(); i++)
      {
         if (!(passes[i]->m_rt->m_name.starts_with("BackBuffer") && passes[i]->m_rt->HasDepth() && !passes[i]->m_rt->IsBackBuffer() && passes[i]->m_commands[0]->m_command != RenderCommand::RC_COPY) && !(passes[i]->m_rt->m_name == "BackBuffer1" && passes[i]->m_commands.size() > 1))
            continue;
         c = &GetCible(passes[i]->m_rt);
         for (size_t k = m_debuts[i] + (passes[i]->m_commands[0]->m_command == RenderCommand::RC_COPY ? 1 : 0); k < m_debuts[i + 1]; k++)
         {
            const Info& f = m_infos[k];
            const RenderCommand* const cmd = passes[i]->m_commands[k - m_debuts[i]];
            const bool vivant = f.vivant;
            int touches = 0;
            for (const Rect& r : c->rects) touches += r.b.Touche(f.boite);
            envois += touches; tri += (double)touches * cmd->m_indicesCount / 3;
            for (int y = f.boite.y0; y <= f.boite.y1; y++)
               for (uint64_t l = (f.contour ? f.contour->l[y] : Ligne(f.boite)) & c->sale.l[y]; l; l &= l - 1)
               {
                  const int q = y * N + std::countr_zero(l);
                  bool v = vivant;
                  for (int s = 0; s < f.nSources && !v; s++)
                     v = m_sources[f.source + s].copie || (f.nSources >= 3);
                  if (v) { vivants[q]++; dernier[q] = 2; }
                  else { fixes[q]++; if (dernier[q] != 1) blocs[q]++; if (dernier[q] == 0 || (dernier[q] == 1 && vivants[q] == 0)) avant[q]++; dernier[q] = 1; }
               }
         }
      }
      if (!c) return;
      for (int q = 0; q < N * N; q++) { m_et[0] += fixes[q]; m_et[1] += vivants[q]; m_et[2] += blocs[q]; m_et[3] += avant[q]; }
      m_et[4] += c->sale.Cases(); m_et[5] += tri; m_et[6] += envois;
      if (++m_nEt < 300) return;
      PLOGI << "EPX etude : par case refaite " << m_et[0] / m_et[4] << " dessins fixes, " << m_et[1] / m_et[4] << " vivants, " << m_et[2] / m_et[4] << " blocs de fixes, " << m_et[3] / m_et[4] << " fixes avant le premier vivant ; par image " << m_et[5] / 300 << " triangles, " << m_et[6] / 300 << " envois";
      m_et = {}; m_nEt = 0;
   }

   void Compte(const vector<RenderPass*>& passes)
   {
      static const bool on = VPin::Nombre("EPX_MESURE", 0) != 0;
      if (!on)
         return;
      static const bool octets = VPin::Nombre("EPX_MESURE", 0) == 4;
      if (octets)
         Octets(passes);
      for (RenderTarget* const rt : m_ordre)
      {
         Cible& c = GetCible(rt);
         if (rt->m_name.starts_with("BackBuffer") && rt->HasDepth() && !rt->IsBackBuffer() && c.mode != M_SAUTE)
         {
            int n = 0;
            for (const Rect& r : c.rects) n += (r.b.x1 - r.b.x0 + 1) * (r.b.y1 - r.b.y0 + 1);
            m_part.push_back(c.mode == M_NORMAL ? 100.f : 100.f * n / (N * N));
            m_nRects += c.rects.size();
            break;
         }
      }
      static const int detail = VPin::Nombre("EPX_MESURE", 0);
      if (detail == 2)
         Etude(passes);
      if (detail == 2)
         for (RenderTarget* const rt : m_ordre)
         {
            const Cible& c = GetCible(rt);
            Zone soi;
            for (size_t i = 0; i < passes.size(); i++)
               if (passes[i]->m_rt == rt)
                  for (size_t k = m_debuts[i]; k < m_debuts[i + 1]; k++)
                     if (m_infos[k].change) { soi.Ajoute(m_infos[k].boite); soi.Ajoute(m_infos[k].ancienne); }
            int r = 0;
            for (const Rect& q : c.rects) r += (q.b.x1 - q.b.x0 + 1) * (q.b.y1 - q.b.y0 + 1);
            auto& e = m_ou[rt->m_name];
            e[0] += soi.Cases(); e[1] += c.sale.Cases(); e[2] += c.mode == M_SAUTE ? 0 : c.mode == M_NORMAL ? N * N : r;
         }
      if (detail == 8)
         for (const Info& f : m_infos)
            if (f.change && !f.dit.empty())
            {
               Zone z;
               if (f.points) z = *f.points;
               else if (f.contour && f.memeForme) z = *f.contour;
               else { if (!f.boite.Vide()) z.Ajoute(f.boite); if (!f.ancienne.Vide()) z.Ajoute(f.ancienne); }
               const int n = z.Cases();
               if (n >= N * N / 20)
               {
                  auto& q = m_quoi[f.dit + (f.points ? " [points]" : f.contour && f.memeForme ? " [contour]" : " [boite]")];
                  q[0]++; q[1] += n; q[2] = max(q[2], (double)n);
               }
            }
      if (detail == 8 && (m_image % 300) == 0)
      {
         for (const auto& [nom, q] : m_quoi)
            PLOGI << "EPX salit " << q[1] / 300 / (N * N) * 100 << " %/image, " << q[0] << " fois, " << 100. * q[1] / q[0] / (N * N) << " % ecran : " << nom;
         m_quoi.clear();
      }
      if ((m_image % 300) == 0)
      {
         PLOGI << "EPX calcul (us) : echanges " << m_reculs << ", dessins " << m_etapes[0] / 300 << ", champs " << m_etapes[1] / 300 << ", copies " << m_etapes[2] / 300 << ", decoupe " << m_etapes[3] / 300 << ", photo et partage " << m_etapes[4] / 300;
         m_etapes = {};
         PLOGI << "EPX photo : " << m_casesScene / 300. << " cases refaites par image dont " << m_casesPhoto / 300. << " depuis la photo, " << m_reprises / 300. << " reprises de la memoire (" << m_ranges / 300. << " rangees), " << m_photosFaites << " photos prises, " << m_refaits << " revues ; " << m_envois / 300. << " envois, " << m_triangles / 300 << " triangles";
         if (!m_gros.empty())
         {
            vector<std::pair<double, string>> v;
            for (const auto& [nom, g] : m_gros)
               v.emplace_back(max(g[1] / 300, max(g[2] / 300 * 100000, g[3] * 100)), "EPX gros " + std::to_string(g[0] / 300) + " envois, " + std::to_string(g[1] / 300) + " triangles, " + std::to_string(g[2] / 3) + " % ecran, bloque " + std::to_string((int)g[3]) + " cases : " + nom);
            std::ranges::sort(v, std::greater {});
            std::map<string, std::array<double, 3>> par;
            for (const auto& [nom, g] : m_gros)
            {
               const size_t a = nom.find(' '), b2 = nom.rfind(" i");
               auto& q = par[nom.substr(a + 1, b2 - a - 1) + nom.substr(nom.rfind(" lit"))]; q[0] += g[0] / 300; q[1] += g[1] / 300; q[2] += g[2] / 3;
            }
            for (const auto& [nom, q] : par) PLOGI << "EPX sorte " << q[2] << " % ecran, " << q[0] << " envois, " << q[1] << " triangles : " << nom;
            for (size_t i = 0; i < v.size() && i < 25; i++) PLOGI << v[i].second;
            m_gros.clear();
         }
         m_casesScene = m_casesPhoto = m_photosFaites = m_refaits = m_envois = 0; m_triangles = 0; m_reprises = m_ranges = 0;
         std::ranges::sort(m_part);
         const auto q = [&](float p) { return m_part.empty() ? 0.f : m_part[(size_t)(p * (m_part.size() - 1))]; };
         PLOGI << "EPX zones : part de l'ecran refaite " << q(.5f) << " % (moitie), " << q(.9f) << " % (9 sur 10), " << q(1.f) << " % (pire) ; rectangles " << m_nRects / 300.f << ", dessins "
               << m_infos.size() << ", changes " << m_changes / 300.f << ", calcul " << m_cpu / 300 << " us";
         if (detail == 5)
         {
            for (const auto& [nom, q] : m_quoi)
               PLOGI << "EPX quoi " << q[0] / 300 << " par image, " << 100. * q[1] / q[0] / (N * N) << " % ecran, rang " << q[2] / q[0] << "  " << nom;
            m_quoi.clear();
         }
         for (const auto& [nom, e] : m_ou)
            PLOGI << "EPX ou : " << nom << " change de soi-meme " << e[0] / 300 / (N * N) * 100 << " %, avec ce qu'il lit " << e[1] / 300 / (N * N) * 100 << " %, refait " << e[2] / 300 / (N * N) * 100 << " %";
         m_ou.clear();
         m_part.clear(); m_nRects = 0; m_changes = 0; m_cpu = 0;
      }
   }

   uint64_t m_image = 1;
   int m_calme = 0; // images de suite sans rien qui bouge
   bool m_bouge = true;
   uint64_t m_serie = 0, m_reprises = 0, m_ranges = 0; // memoire d'etats
   ankerl::unordered_dense::segmented_map<const RenderTarget*, Cible> m_cibles; // adresses stables
   vector<RenderTarget*> m_ordre;
   vector<Info> m_infos;
   vector<Source> m_sources;
   struct Lu { RenderTarget* rt; int kx, ky, n; Lecture type; float gain; size_t passe; bool vide; Champ c; };
   vector<std::unique_ptr<Lu>> m_lus;
   vector<size_t> m_debuts;
   vector<Mode> m_mode;
   vector<float> m_part;
   std::map<string, std::pair<double, double>> m_octets;
   int m_nOctets = 0;
   std::map<ShaderUniforms, uint64_t> m_detail;
   std::map<string, std::array<double, 3>> m_quoi;
   std::deque<vector<Rect>> m_listes;
   size_t m_nListes = 0, m_envois = 0, m_casesPhoto = 0, m_casesScene = 0, m_photosFaites = 0, m_refaits = 0;
   double m_triangles = 0;
   int m_age = 0;
   uint64_t m_reculs = 0;
   std::array<uint64_t, 5> m_etapes {};
   std::map<string, std::array<double, 4>> m_gros;
   bool m_photosPerdues = false;
   int m_travail = 0, m_nEt = 0;
   std::array<double, 8> m_et {};
   int m_rang = 0, m_nRep = 0;
   std::array<double, 4> m_rep {};
   std::map<string, std::array<double, 3>> m_ou;
   uint64_t m_cpu = 0;
   size_t m_nRects = 0, m_changes = 0;
};
