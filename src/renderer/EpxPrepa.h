// license:GPLv3+
// EpxPrepa.h : tout ce que la carte graphique doit compiler l'est sous l'écran de démarrage, jamais pendant la partie.
// Un dessin jamais fait (matière, mélange, format) coûte 20 à 70 ms au pilote la première fois : c'était l'à-coup du début de partie.
// EPX retient chaque dessin rencontré (epx-dessins.bin, epx-matieres.txt) ; la liste livrée avec le programme (assets/epx) couvre le tout
// premier lancement. Le résultat du pilote est gardé (epx-pilote.bin) : les lancements suivants ne recompilent rien. EPX_PREPA=0 coupe.
#pragma once
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <vector>

extern "C" {
typedef FILE* (*EpxOuvre)(const char* nom, const char* mode);
#if defined(_WIN32) && defined(EPX_BGFX_DLL)
#define EPX_BGFX __declspec(dllimport)
#else
#define EPX_BGFX
#endif
EPX_BGFX void epx_dessins(EpxOuvre ouvre); // avant bgfx::init
EPX_BGFX void epx_prepare(int phase); // 1 : préparer tout ce qui peut l'être, 0 : fini, garder le résultat
EPX_BGFX uint32_t epx_reste(uint32_t* faits); // dessins encore en attente, et compilés jusqu'ici
}

class EpxPrepa final
{
public:
   inline static std::filesystem::path s_livre, s_perso; // dossiers des listes : livrées, et celles de cette machine

   static bool Actif()
   {
      static const bool a = !std::getenv("EPX_PREPA") || std::getenv("EPX_PREPA")[0] != '0';
      return a;
   }

   static FILE* Ouvre(const char* const nom, const char* const mode)
   {
      const bool livre = mode[0] == 'L'; // « L » : lire la version livrée
      const std::filesystem::path p = (livre ? s_livre : s_perso) / nom;
#ifdef _WIN32
      const std::string m = livre ? "rb" : mode;
      return _wfopen(p.c_str(), std::wstring(m.begin(), m.end()).c_str());
#else
      return fopen(p.c_str(), livre ? "rb" : mode);
#endif
   }

   // Matières simplifiées déjà rencontrées : « options calcul »
   static const std::set<std::pair<std::string, uint32_t>>& Matieres()
   {
      static bool lu = false;
      if (!lu && Actif())
      {
         lu = true;
         for (const auto& d : { s_livre, s_perso })
         {
            std::ifstream f(d / "epx-matieres.txt");
            uint32_t o;
            for (std::string n; f >> o >> n;)
               s_matieres.emplace(n, o);
         }
      }
      return s_matieres;
   }
   static void Retient(const char* const calcul, const uint32_t options)
   {
      Matieres();
      if (!Actif() || !s_matieres.emplace(calcul, options).second)
         return;
      std::ofstream f(s_perso / "epx-matieres.txt", std::ios::app);
      f << options << ' ' << calcul << '\n';
   }

   inline static std::atomic<int> s_phase { 0 }; // 0 : jeu, 1 : demandé, 2 : en cours, 3 : à finir

   // Fil d'affichage, avant chaque image. cree : fabrique les matières connues
   template <class F> static void Avance(F&& cree)
   {
      if (int p = 1; s_phase.compare_exchange_strong(p, 2))
      {
         for (const auto& [n, o] : std::set(Matieres()))
            cree(n, o);
         epx_prepare(1);
      }
      else if (p == 3 && s_phase.compare_exchange_strong(p, 0))
         epx_prepare(0);
   }

private:
   inline static std::set<std::pair<std::string, uint32_t>> s_matieres;
};
