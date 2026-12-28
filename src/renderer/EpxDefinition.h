// license:GPLv3+
// EpxDefinition.h : definition automatique (mode performance, partie 32). Le moteur chronometre ses images et retient, pour chaque table,
// ce que demandent ses moments les plus lourds ; au lancement suivant il choisit la plus haute definition qui tient la cadence de l'ecran.
// Rien a regler par table. Un reglage AAFactor different de 1 garde la priorite.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "EpxPerf.h"
class EpxDefinition
{
public:
   static EpxDefinition& Ici() { static EpxDefinition d; return d; }
   static constexpr float MINI = 0.6f, MARGE = 1.f; // MARGE : prix de la puce (9 images sur 10) permis, en images

   // Cadence a tenir : celle de l'ecran, ou moins si la table est limitee plus bas. EPX_CADENCE pour les mesures
   static float Cadence(const float voulue, const float ecran)
   {
      static const float v = std::getenv("EPX_CADENCE") ? (float)std::atof(std::getenv("EPX_CADENCE")) : 0.f;
      return v > 0.f ? v : ecran > 1.f ? std::min(voulue, ecran) : voulue < 1000.f ? voulue : 60.f;
   }

   // Au chargement. cadence : images par seconde visees
   float Choisit(const std::filesystem::path& fichier, const std::string& table, const float voulue, const float cadence)
   {
      const std::lock_guard<std::mutex> g(m_verrou);
      m_fichier = fichier;
      m_table = table;
      m_prix.clear();
      m_gpu.clear();
      m_ecarts.clear();
      m_images = 0;
      m_session = 0.f;
      m_definition = voulue;
      const char* const v = std::getenv("EPX_DEF"); // etude : definition imposee
      m_actif = EpxPerf::Definition() && !v;
      if (v)
         return m_definition = std::clamp((float)std::atof(v), 0.25f, 2.f);
      if (!m_actif)
         return voulue;
      std::ifstream f(fichier);
      for (std::string l; std::getline(f, l);)
         if (const size_t t = l.find('\t'); t != std::string::npos)
            m_prix[l.substr(t + 1)] = (float)std::atof(l.c_str());
      if (voulue == 1.f && m_prix.contains(table) && cadence > 1.f)
      {
         const float prix = m_prix[table], budget = MARGE * 1000.f / cadence;
         while (m_definition > MINI + 0.01f && prix * Part(m_definition) > budget)
            m_definition -= 0.05f;
      }
      return m_definition;
   }

   // A chaque image finie. puce et ecart (depuis l'image d'avant) en ms
   void Image(const float puce, const float ecart, const float cadence)
   {
      const std::lock_guard<std::mutex> g(m_verrou);
      if (!m_actif || cadence <= 1.f || ++m_images < 120) // les toutes premieres images ; ensuite l annonce de la table compte aussi : sur Dr. Dude et Scared Stiff c est elle la plus lourde
         return;
      m_gpu.push_back(puce);
      m_ecarts.push_back(ecart);
      if (m_gpu.size() < 600)
         return;
      const float periode = 1000.f / cadence;
      std::nth_element(m_gpu.begin(), m_gpu.begin() + 540, m_gpu.end());
      float prix = m_gpu[540];
      const auto tard = std::count_if(m_ecarts.begin(), m_ecarts.end(), [&](const float e) { return e > 1.15f * periode; });
      if (tard > 48 && prix > 0.85f * periode)
         prix = std::max(prix, 1.1f * MARGE * periode); // images vraiment en retard a cause de la puce
      else
         prix = std::min(prix, MARGE * periode); // la cadence tient : la puce avait la place (ou tournait au ralenti)
      std::nth_element(m_ecarts.begin(), m_ecarts.begin() + 540, m_ecarts.end());
      if (const float image = m_ecarts[540]; image > 1.03f * periode && prix > 0.7f * periode)
         prix = std::max(prix, std::min(image, 1.15f * prix)); // l'envoi a l'ecran se paie aussi, la puce ne le compte pas
      if (prix / Part(m_definition) > m_session)
      {
         m_session = prix / Part(m_definition);
         if (m_session > 1.03f * (m_prix.contains(m_table) ? m_prix[m_table] : 0.f))
         { // note tout de suite : la table peut etre fermee brutalement
            m_prix[m_table] = m_session;
            Ecrit();
         }
      }
      m_gpu.clear();
      m_ecarts.clear();
   }

   // A la fermeture de la table
   void Fin()
   {
      const std::lock_guard<std::mutex> g(m_verrou);
      if (!m_actif || m_session <= 0.f)
         return;
      m_actif = false;
      const float avant = m_prix.contains(m_table) ? m_prix[m_table] : 0.f;
      m_prix[m_table] = std::max(m_session, m_images > 10800 ? 0.93f * avant : avant); // longue partie sans retard : la definition remonte peu a peu
      Ecrit();
   }
   float Prix() const { return m_prix.contains(m_table) ? m_prix.at(m_table) : 0.f; }

private:
   void Ecrit() const
   {
      std::error_code e;
      const std::filesystem::path neuf = std::filesystem::path(m_fichier).concat(".neuf");
      {
         std::ofstream f(neuf);
         for (const auto& [t, p] : m_prix)
            f << p << '\t' << t << '\n';
         if (!f.good())
            return;
      }
      std::filesystem::rename(neuf, m_fichier, e);
   }
   std::mutex m_verrou;
   static float Part(const float d) { return 0.4f + 0.6f * d * d; } // part du temps qui suit le nombre de pixels (mesure : White Water a 100, 85 et 75 %)
   std::filesystem::path m_fichier;
   std::string m_table;
   std::map<std::string, float> m_prix; // ms a 100 %
   std::vector<float> m_gpu, m_ecarts;
   uint64_t m_images = 0;
   float m_session = 0.f, m_definition = 1.f;
   bool m_actif = false;
};
