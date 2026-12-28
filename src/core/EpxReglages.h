// license:GPLv3+
// EpxReglages.h : fichiers de reglages .epx. Les reglages courants vivent dans une seule section [Settings], avec des noms simples ;
// tout le reste garde les sections de VPX. A la lecture [Settings] est range dans les sections, a l'ecriture il en ressort.
#pragma once

namespace EpxReglages
{
struct Nom { const char *simple, *section, *cle, *aide, *groupe; };
inline constexpr Nom noms[] = {
   { "Performance", "Player", "EpxPerformance", "0 = exact picture, 1 = faster, for small graphics chips: shorter lamp fades, simple clear plastics, lighter colors", "Speed and picture" },
   { "MaxFPS", "Player", "MaxFramerate", "Images per second limit. Empty = your screen's speed, 0 = no limit", "" },
   { "VSync", "Player", "SyncMode", "0 = off, 1 = vertical sync, 2 = adaptive, 3 = frame pacing", "" },
   { "AntiAliasing", "Player", "AAFactor", "1 = normal, 2 = smoothest (4 times more work), 0.5 = for very small graphics chips", "" },
   { "EdgeSmoothing", "Player", "FXAA", "0 = off, 1 to 7 = stronger and stronger", "" },
   { "Sharpen", "Player", "Sharpen", "0 = off, 1 = light, 2 = strong", "" },
   { "Reflections", "Player", "PFReflection", "0 = none ... 5 = everything reflects on the table", "" },
   { "LoadingScreen", "Player", "EpxSplash", "1 = show the EPX screen while a table loads, 0 = no", "" },
   { "MusicVolume", "Player", "MusicVolume", "0 to 100: music and voices", "Sound" },
   { "SoundVolume", "Player", "SoundVolume", "0 to 100: ball, flippers, bumpers", "" },
   { "MusicSpeakers", "Player", "SoundDeviceBG", "Name of the sound device. Empty = default", "" },
   { "SoundSpeakers", "Player", "SoundDevice", "Name of the sound device. Empty = default", "" },
   { "Cabinet", "Player", "BGSet", "0 = desktop, 1 = pinball cabinet (screen turned)", "Table screen" },
   { "TableScreen", "Player", "PlayfieldDisplay", "Name of the screen. Empty = main screen", "" },
   { "TableFullScreen", "Player", "PlayfieldFullScreen", "0 = window, 1 = full screen", "" },
   { "TableX", "Player", "PlayfieldWndX", "", "" },
   { "TableY", "Player", "PlayfieldWndY", "", "" },
   { "TableWidth", "Player", "PlayfieldWidth", "", "" },
   { "TableHeight", "Player", "PlayfieldHeight", "", "" },
   { "Backglass", "Backglass", "BackglassOutput", "0 = off, 1 = its own window, 2 = inside the table window", "Backglass screen (the picture behind the table)" },
   { "BackglassScreen", "Backglass", "BackglassDisplay", "Name of the screen", "" },
   { "BackglassFullScreen", "Backglass", "BackglassFullScreen", "0 = window, 1 = full screen", "" },
   { "BackglassX", "Backglass", "BackglassWndX", "", "" },
   { "BackglassY", "Backglass", "BackglassWndY", "", "" },
   { "BackglassWidth", "Backglass", "BackglassWidth", "", "" },
   { "BackglassHeight", "Backglass", "BackglassHeight", "", "" },
   { "DMD", "ScoreView", "ScoreViewOutput", "0 = off, 1 = its own window, 2 = inside the table window", "DMD screen (the dot display with the score)" },
   { "DMDScreen", "ScoreView", "ScoreViewDisplay", "Name of the screen", "" },
   { "DMDFullScreen", "ScoreView", "ScoreViewFullScreen", "0 = window, 1 = full screen", "" },
   { "DMDX", "ScoreView", "ScoreViewWndX", "", "" },
   { "DMDY", "ScoreView", "ScoreViewWndY", "", "" },
   { "DMDWidth", "ScoreView", "ScoreViewWidth", "", "" },
   { "DMDHeight", "ScoreView", "ScoreViewHeight", "", "" },
};

inline const Nom* Trouve(const string& section, const string& cle)
{
   for (const Nom& n : noms) if (section == n.section && cle == n.cle) return &n;
   return nullptr;
}
// Fichier neuf : une page, rien que les reglages courants
inline void Modele(const std::filesystem::path& chemin)
{
   std::ofstream f(chemin);
   f << "; Enhanced Pinball X - settings\n; Leave a line empty to keep the default. Delete this file to start again.\n; For one table only: put a file with the table's name next to it (My Table.epx) with only the lines you want to change.\n\n[Settings]\n";
   for (const Nom& n : noms)
   {
      if (n.groupe[0]) f << "\n; ---- " << n.groupe << " ----\n";
      if (n.aide[0]) f << "; " << n.aide << '\n';
      f << n.simple << " =\n";
   }
}

// Lecture : on accepte les noms simples sans se soucier des majuscules
template <class Ini> void Ouvre(Ini& ini)
{
   if (!ini.has("Settings"s)) return;
   auto simples = ini["Settings"s];
   for (const auto& [cle, valeur] : simples)
   {
      const Nom* trouve = nullptr;
      for (const Nom& n : noms) if (StrCompareNoCase(cle, string(n.simple))) trouve = &n;
      if (trouve) ini[trouve->section][trouve->cle] = valeur;
      else if (!valeur.empty()) PLOGW << "Unknown setting '" << cle << "' in [Settings]";
   }
   ini.remove("Settings"s);
}

// Ecriture
template <class Ini> Ini Range(const Ini& source)
{
   Ini ini = source, sortie;
   for (const Nom& n : noms)
      if (ini.has(n.section) && ini[n.section].has(n.cle))
      {
         sortie["Settings"s][n.simple] = ini[n.section][n.cle];
         ini[n.section].remove(n.cle);
      }
   for (const auto& [section, valeurs] : ini)
      for (const auto& [cle, valeur] : valeurs)
         if (!valeur.empty()) sortie[section][cle] = valeur; // le fichier ne garde que ce qui a ete regle
   return sortie;
}
}
