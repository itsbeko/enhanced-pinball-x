// license:GPLv3+
// EpxPerf.h : mode performance, coupe par defaut (l'image reste alors exacte). Vaut pour toutes les tables, sans les modifier.
//  1 fondus des lampes plus courts : une lampe arrivee a sa force n'est plus redessinee
//  2 plastiques transparents simples : sans copie, flou ni deformation de l'image derriere eux
//  4 couleurs de travail sur 32 bits au lieu de 64 : deux fois moins de memoire a lire et ecrire
//  8 lampe dont la lumiere varie a peine : elle garde sa valeur jusqu'a ce que l'ecart compte, ou que la lampe se calme
// 16 beaucoup de lampes changent a la fois : elles passent a tour de role, chacune tout entiere
// 32 definition choisie par le moteur, table par table, d'apres ses propres mesures (EpxDefinition.h)
#pragma once
#include <cstdlib>
namespace EpxPerf
{
inline int choix = 0;
inline constexpr float FONDU = 4.f;
inline constexpr float HALO = 4.f;
inline void Regle(const bool actif)
{
   const char* const v = std::getenv("EPX_PERF"); // etude : force les parties voulues
   choix = v ? std::atoi(v) : actif ? 63 : 0;
}
inline float Fondu() { return (choix & 1) ? FONDU : 1.f; }
inline bool Rampes() { return (choix & 2) != 0; }
inline float Attente()
{
   static const float seuil = std::getenv("EPX_ATTENTE") ? (float)std::atof(std::getenv("EPX_ATTENTE")) : 0.f; // etude seulement : attendre par cases fait des carres visibles (vu en jeu le 28/12)
   return (choix & 8) ? seuil : 0.f;
}
inline float AttenteFlou()
{
   static const float seuil = std::getenv("EPX_ATTENTE_FLOU") ? (float)std::atof(std::getenv("EPX_ATTENTE_FLOU")) : 0.f;
   return (choix & 8) ? seuil : 0.f;
}
inline constexpr int PATIENCE = 4; // images d'attente au plus
// Une grande lueur tres faible (mesure le 28 12 : 93 % des grandes lampes des images lourdes ajoutent moins de 0,004) attend un peu plus, pour changer en meme temps que les autres
inline bool Apport() { static const bool v = !std::getenv("EPX_APPORT") || std::getenv("EPX_APPORT")[0] != '0'; return v; }
inline float SeuilFaible() { static const float v = std::getenv("EPX_FAIBLE") ? (float)std::atof(std::getenv("EPX_FAIBLE")) : 0.02f; return v; }
inline bool Faible(const float apport) { return Apport() && apport < SeuilFaible(); }
inline int Patience(const float apport) { static const int longue = std::getenv("EPX_PATIENCE") ? std::atoi(std::getenv("EPX_PATIENCE")) : 10; return Faible(apport) ? longue : PATIENCE; }
inline bool Tient() { return (choix & 24) != 0; }
inline float Infime()
{
   static const float seuil = std::getenv("EPX_INFIME") ? (float)std::atof(std::getenv("EPX_INFIME")) : 0.01f;
   return (choix & 8) ? seuil : 0.f;
}
inline float Part()
{
   static const float part = std::getenv("EPX_PART") ? (float)std::atof(std::getenv("EPX_PART")) : 0.25f; // mesure le 28 12 : 0,25 tient mieux les pointes que 0,35
   return (choix & 16) ? part : 0.f;
}
inline bool Definition() { return (choix & 32) != 0; }
inline bool Couleurs() { return (choix & 4) != 0; }
}
