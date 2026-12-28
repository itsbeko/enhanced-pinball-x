// license:GPLv3+
// EpxNoire.h : boite noire. EPX_NOIRE=fichier : une ligne JSON par image avec les vrais temps de chacune de ses passes sur la puce ;
// si elle depasse EPX_LENTE ms (8,33 par defaut), ce qui a change a cette image (lampes : force avant et apres, surface) est ajoute.
// Les temps de passe de bgfx::getStats() portent le nom des passes de l'image courante mais les durees d'une image plus ancienne :
// bgfx est donc modifie (epx_temps) pour rendre chaque duree avec le numero de son image.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "bgfx/bgfx.h"

struct EpxTemps { uint32_t image, vue; uint64_t debut, fin; };
#if defined(_WIN32) && defined(EPX_BGFX_DLL)
extern "C" __declspec(dllimport) uint32_t epx_temps(uint32_t depuis, EpxTemps* sortie, uint32_t place);
#else
extern "C" uint32_t epx_temps(uint32_t depuis, EpxTemps* sortie, uint32_t place);
#endif

class EpxNoire
{
public:
   struct Change { std::string nom, cible; const char* sorte; float avant, apres; int cases; float apport = 0.f; int visibles = 0; /* lumiere ajoutee ou retiree : la plus forte case, et combien de cases au-dessus de 1/500 */ };
   struct Couche { std::string nom; char sorte; bool change, vivant; float ecrans; }; // sorte : L lampe, + autre addition, T transparent, O opaque
   struct Image
   {
      uint32_t numero = 0;
      uint64_t remise = 0; // heure de remise a la puce (us)
      float analyse = 0, commandes = 0, flip = 0, attente = 0, sommeil = 0, script = 0, physique = 0, preparation = 0; // ms
      float triangles = 0, ecrans = 0; /* triangles envoyes, surface peinte en ecrans, dans la scene */
      float part = 0; // de la scene redessinee, en %
      int rects = 0, lampes = 0, autres = 0, dessins = 0, photos = 0, envois = 0, casesScene = 0;
      bool perdues = false, close = false;
      std::vector<std::pair<uint16_t, int>> vues; // vue bgfx, nom
      std::vector<Change> changes;
      std::vector<Couche> couches;
      std::map<uint16_t, float> ms;
      double puce = -1;
   };
   static inline uint64_t s_avantFlip = 0;
   static EpxNoire& Ici() { static EpxNoire n; return n; }
   static bool Actif() { static const bool a = std::getenv("EPX_NOIRE") != nullptr; return a; }
   void Nom(std::string s) { std::erase_if(s, [](const char c) { return c >= '0' && c <= '9'; }); m_nom = Numero(s); }
   void Vue(const uint16_t v) { m_cours.vues.emplace_back(v, m_nom); }
   Image& Cours() { return m_cours; }

   // L'image vient d'etre confiee a la puce
   void Remise(const uint32_t numero, const uint64_t heure)
   {
      m_cours.numero = numero;
      m_cours.remise = heure;
      m_file.push_back(std::move(m_cours));
      m_cours = Image {};
      m_nom = Numero("autre");
      EpxTemps t[256];
      for (uint32_t n; (n = epx_temps(m_lu, t, 256)) > 0; m_lu += n)
         for (uint32_t i = 0; i < n; i++)
            for (Image& im : m_file)
               if (im.numero == t[i].image)
               {
                  const double ms = (double)(t[i].fin - t[i].debut) * 1000.0 / (double)bgfx::getStats()->gpuTimerFreq;
                  if (t[i].vue >= bgfx::getCaps()->limits.maxViews) im.puce = ms;
                  else im.ms[(uint16_t)t[i].vue] += (float)ms;
                  break;
               }
      while (m_file.size() > 12)
      {
         Ecrit(m_file.front(), m_file[1].remise);
         m_file.erase(m_file.begin());
      }
   }

private:
   EpxNoire()
   {
      if (const char* const f = std::getenv("EPX_NOIRE"))
         m_f = std::fopen(f, "w");
      if (m_f) std::setvbuf(m_f, nullptr, _IOFBF, 1 << 20);
      if (const char* const v = std::getenv("EPX_LENTE")) m_lente = std::atof(v);
      bgfx::setDebug(BGFX_DEBUG_PROFILER);
   }
   ~EpxNoire() { if (m_f) std::fclose(m_f); }
   int Numero(const std::string& s)
   {
      const auto [it, neuf] = m_noms.try_emplace(s, (int)m_noms.size());
      if (neuf && m_f) std::fprintf(m_f, "{\"nom\":%d,\"texte\":\"%s\"}\n", it->second, Propre(s).c_str());
      return it->second;
   }
   static std::string Propre(std::string s) { for (char& c : s) if (c == '"' || c == '\\' || (unsigned char)c < 32) c = '_'; return s; }
   void Ecrit(const Image& im, const uint64_t suivante)
   {
      if (!m_f) return;
      const double ecart = (double)(suivante - im.remise) / 1000.;
      std::fprintf(m_f, "{\"n\":%u,\"t\":%.3f,\"ecart\":%.3f,\"puce\":%.3f,\"analyse\":%.3f,\"commandes\":%.3f,\"flip\":%.3f,\"attente\":%.3f,\"sommeil\":%.3f,\"script\":%.3f,\"physique\":%.3f,\"preparation\":%.3f,"
         "\"part\":%.1f,\"rects\":%d,\"lampes\":%d,\"autres\":%d,\"dessins\":%d,\"photos\":%d,\"cases\":%d,\"envois\":%d,\"triangles\":%.0f,\"ecrans\":%.3f,\"perdues\":%d,\"passes\":[",
         im.numero, im.remise / 1000., ecart, im.puce, im.analyse, im.commandes, im.flip, im.attente, im.sommeil, im.script, im.physique, im.preparation,
         im.part, im.rects, im.lampes, im.autres, im.dessins, im.photos, im.casesScene, im.envois, im.triangles, im.ecrans, (int)im.perdues);
      bool un = false;
      for (const auto& [v, nom] : im.vues)
         if (const auto it = im.ms.find(v); it != im.ms.end() && it->second > 0.002f)
         {
            std::fprintf(m_f, "%s[%d,%.3f]", un ? "," : "", nom, it->second);
            un = true;
         }
      std::fputs("]", m_f);
      if (im.puce > m_lente)
      {
         std::fputs(",\"change\":[", m_f);
         un = false;
         for (const Change& c : im.changes)
         {
            std::fprintf(m_f, "%s[\"%s\",\"%s\",\"%s\",%.4f,%.4f,%d,%.5f,%d]", un ? "," : "", Propre(c.nom).c_str(), Propre(c.cible).c_str(), c.sorte, c.avant, c.apres, c.cases, c.apport, c.visibles);
            un = true;
         }
         std::fputs("],\"couches\":[", m_f);
         un = false;
         for (const Couche& c : im.couches)
         {
            std::fprintf(m_f, "%s[\"%s\",\"%c\",%d,%d,%.3f]", un ? "," : "", Propre(c.nom).c_str(), c.sorte, (int)c.change, (int)c.vivant, c.ecrans);
            un = true;
         }
         std::fputs("]", m_f);
      }
      std::fputs("}\n", m_f);
      if (im.numero % 1000 == 0) std::fflush(m_f);
   }
   std::FILE* m_f = nullptr;
   double m_lente = 8.333;
   uint32_t m_lu = 0;
   int m_nom = 0;
   std::map<std::string, int> m_noms;
   Image m_cours;
   std::vector<Image> m_file;
};
