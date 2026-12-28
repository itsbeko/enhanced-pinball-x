// license:GPLv3+
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

// Une adresse en memoire resert apres une destruction, ce numero jamais
inline uint64_t EpxNumero() { static std::atomic<uint64_t> n { 1 }; return n++; }

// Position utilisable ? Des sommets inutilises ne sont jamais remplis. Teste les bits : en maths rapides, le compilateur retire les tests de NaN
inline bool EpxSain(const float* const p)
{
   for (int k = 0; k < 3; k++)
   {
      uint32_t b;
      memcpy(&b, p + k, 4);
      if ((b & 0x7FFFFFFFu) > 0x47C35000u) // |x| > 100000, infini, NaN
         return false;
   }
   return true;
}

struct EpxBoite // en cases, bornes comprises ; vide si x1 < x0
{
   int8_t x0 = 0, y0 = 0, x1 = 63, y1 = 63;
   bool Vide() const { return x1 < x0 || y1 < y0; }
   bool Touche(const EpxBoite& b) const { return !Vide() && !b.Vide() && x0 <= b.x1 && b.x0 <= x1 && y0 <= b.y1 && b.y0 <= y1; }
};

struct EpxRect { EpxBoite b; uint16_t x, y, w, h; };

// Vue a ne dessiner que si l'image rendue par la fenetre a cet age (bibliotheque graphique d'EPX) ; 0 : toujours
#if defined(_WIN32) && defined(EPX_BGFX_DLL)
extern "C" __declspec(dllimport) void epx_age(uint16_t vue, uint8_t age);
#else
extern "C" void epx_age(uint16_t vue, uint8_t age);
#endif
