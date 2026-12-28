// license:GPLv3+
// VPin : optimisations pour les petites puces graphiques. Chacune se coupe avec VPIN_<NOM>=0.
#pragma once
#include <cstdlib>
#include "EpxPerf.h"
#include "EpxDefinition.h"
#include <fstream>
namespace VPin
{
inline bool On(const char* name) { const char* v = std::getenv(name); return !v || v[0] != '0'; }
// Scène en R11G11B10 (32 bits par pixel au lieu de 64). COUPÉ par défaut : les lampes et flashs sortent une couleur négative (light.cpp, flasher.cpp),
// que ce format ramène à zéro : toutes les lumières disparaissent. Vérifier avec lumieres.py avant de le rallumer.
inline bool Pixels32() { static const char* v = std::getenv("VPIN_PIXELS32"); return EpxPerf::Couleurs() || (v && v[0] == '1'); }
inline bool Alterne() { static const bool v = On("VPIN_ALTERNE"); return v; }       // fronton et afficheur une image sur deux, en alternance
inline bool TriProfondeur() { static const bool v = On("VPIN_TRI"); return v; }     // objets opaques strictement du plus proche au plus loin
inline bool Couche() // calque automatique (VPinCouche.h) ; VPIN_VERIF=<fichier> : coupé tant que ce fichier existe (comparaison au pixel près)
{
   static const bool v = On("VPIN_COUCHE");
   static const char* const verif = std::getenv("VPIN_VERIF");
   return v && !(verif && std::ifstream(verif).good());
}
inline int Nombre(const char* name, int def) { const char* v = std::getenv(name); return v ? std::atoi(v) : def; }
inline int ReflDiv() { static const int v = Nombre("VPIN_REFLETS_DIV", 1) >= 2 ? 2 : 1; return v; }  // reflets en demi-taille (tables lourdes)
inline bool ReflAlterne() { static const bool v = Nombre("VPIN_REFLETS_ALTERNE", 0) != 0; return v; } // reflets une image sur deux (tables lourdes)
}
