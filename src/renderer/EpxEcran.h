// license:GPLv3+
// EPX : avec plusieurs ecrans, le pilote NVIDIA de Linux cale toutes les fenetres sur un ecran de son choix, souvent le fronton a 60 Hz.
// On lui designe celui de la table, avant qu'il ne demarre. Sans effet ailleurs, et un choix deja fait par l'utilisateur est garde.
#pragma once
#if defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#include <cstdlib>
#include <cstring>
#include <SDL3/SDL.h>

inline void EpxCaleSurEcran(const int gauche, const int haut)
{
   const char* const pilote = SDL_GetCurrentVideoDriver();
   if (!pilote || strcmp(pilote, "x11") != 0 || getenv("__GL_SYNC_DISPLAY_DEVICE"))
      return;
   struct Moniteur { unsigned long nom; int primaire, automatique, nSorties, x, y, w, h, mw, mh; unsigned long* sorties; }; // XRRMonitorInfo
   void* const x11 = dlopen("libX11.so.6", RTLD_NOW);
   void* const xrr = dlopen("libXrandr.so.2", RTLD_NOW);
   if (!x11 || !xrr)
      return;
   const auto ouvre = (void* (*)(const char*))dlsym(x11, "XOpenDisplay");
   const auto ferme = (int (*)(void*))dlsym(x11, "XCloseDisplay");
   const auto racine = (unsigned long (*)(void*))dlsym(x11, "XDefaultRootWindow");
   const auto nom = (char* (*)(void*, unsigned long))dlsym(x11, "XGetAtomName");
   const auto libere = (int (*)(void*))dlsym(x11, "XFree");
   const auto liste = (Moniteur* (*)(void*, unsigned long, int, int*))dlsym(xrr, "XRRGetMonitors");
   const auto rend = (void (*)(Moniteur*))dlsym(xrr, "XRRFreeMonitors");
   void* const d = ouvre && ferme && racine && nom && libere && liste && rend ? ouvre(nullptr) : nullptr;
   if (!d)
      return;
   int n = 0;
   if (Moniteur* const m = liste(d, racine(d), 1, &n); m)
   {
      for (int i = 0; i < n; i++)
         if (m[i].x == gauche && m[i].y == haut)
            if (char* const s = nom(d, m[i].nom); s)
            {
               setenv("__GL_SYNC_DISPLAY_DEVICE", s, 0);
               PLOGI << "EPX : images calees sur l'ecran de la table (" << s << ')';
               libere(s);
               break;
            }
      rend(m);
   }
   ferme(d);
}
#else
inline void EpxCaleSurEcran(int, int) { }
#endif
