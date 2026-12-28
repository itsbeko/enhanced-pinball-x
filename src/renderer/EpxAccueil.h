// license:GPLv3+
// EpxAccueil.h : l'écran de démarrage. Une fenêtre à part, dessinée par le processeur, posée là où le plateau va apparaître : le logo,
// le nom de la table, et une bille d'acier qui avance avec le chargement. Réglage « Player.EpxSplash » ; EPX_ACCUEIL=0 coupe.
// EPX_AFFICHE=<image> : une image au choix remplit l'écran (écran debout), le chargement passe dessous.
#pragma once
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class EpxAccueil final
{
public:
   static EpxAccueil& Ici() { static EpxAccueil a; return a; }

   // sens : de combien le plateau est tourné sur cet écran (0, 90, 180, 270)
   void Ouvre(SDL_Window* const plateau, const float sens, const std::string& table, const std::filesystem::path& ressources)
   {
      const char* const v = std::getenv("EPX_ACCUEIL");
      if (m_fen || !plateau || (v && v[0] == '0'))
         return;
      int x = 0, y = 0, w = 0, h = 0;
      if (!SDL_GetWindowPosition(plateau, &x, &y) || !SDL_GetWindowSize(plateau, &w, &h) || w < 320 || h < 240)
         return;
      SDL_PropertiesID p = SDL_CreateProperties();
      SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Enhanced Pinball X");
      SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
      SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
      SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
      SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
      SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN, true);
      m_fen = SDL_CreateWindowWithProperties(p);
      SDL_DestroyProperties(p);
      SDL_Surface* const s = m_fen ? SDL_GetWindowSurface(m_fen) : nullptr;
      if (!s)
      {
         Ferme();
         return;
      }
      m_fil = std::this_thread::get_id();
      m_francais = EnFrancais();
      m_tour = ((int)std::lround(sens / 90.f) % 4 + 4) % 4;
      m_w = (m_tour & 1) ? s->h : s->w;
      m_h = (m_tour & 1) ? s->w : s->h;
      m_k = (float)std::min(m_w, m_h) / 1080.f;
      m_fond.assign((size_t)m_w * m_h, FOND);
      const char* const im = std::getenv("EPX_AFFICHE");
      m_affiche = im && im[0] && m_h > m_w && Affiche(im);
      m_ttf = TTF_Init();
      const std::string chemin = (const char*)(ressources / "LiberationSans-Regular.ttf").u8string().c_str();
      m_petite = m_ttf ? TTF_OpenFont(chemin.c_str(), 30.f * m_k) : nullptr;
      if (TTF_Font* const f = m_ttf ? TTF_OpenFont(chemin.c_str(), 40.f * m_k) : nullptr; f)
      {
         Ecrit(m_fond, f, table, m_w * 0.5f, m_affiche ? Bas(278) : Y(590), IVOIRE);
         TTF_CloseFont(f);
      }
      if (!m_affiche)
         Logo(ressources / "epx" / "logo.png");
      m_ouvert = SDL_GetTicks();
      m_vu = -1.f;
      m_dernier = 0;
      Dessine(true);
   }

   // Depuis n'importe quel fil ; seul celui de la fenêtre dessine. valeur : 0 à 100, négative = inchangée
   void Montre(const std::string& texte, const float valeur)
   {
      {
         const std::lock_guard<std::mutex> g(m_verrou);
         m_texte = m_francais ? Francais(texte) : texte;
      }
      if (valeur >= 0.f)
         m_but = std::max(m_but.load(), std::min(valeur, 100.f));
      Dessine(false);
   }

   void Dessine(const bool force)
   {
      if (!m_fen || std::this_thread::get_id() != m_fil)
         return;
      const uint64_t t = SDL_GetTicks();
      if (!force && t - m_dernier < 16)
         return;
      const float dt = (float)(t - m_dernier);
      m_dernier = t;
      SDL_PumpEvents();
      m_vu = m_vu < 0.f ? 0.f : m_vu + (m_but - m_vu) * (1.f - std::exp(-dt / 180.f)); // la bille roule, elle ne saute pas
      SDL_Surface* const s = SDL_GetWindowSurface(m_fen);
      if (!s || !SDL_LockSurface(s))
         return;
      // Seule la bande de la bille et du texte change
      const int y0 = force ? 0 : (int)(m_affiche ? Bas(235) : Y(660)), y1 = force ? m_h : (int)(m_affiche ? Bas(110) : Y(830));
      m_bande.assign(m_fond.begin() + (size_t)y0 * m_w, m_fond.begin() + (size_t)y1 * m_w);
      m_haut = y0;
      const float r = 15.f * m_k, xa = m_w * 0.5f - 300.f * m_k, xb = m_w * 0.5f + 300.f * m_k, y = m_affiche ? Bas(150) : Y(700), x = xa + (xb - xa) * m_vu / 100.f;
      Flipper(m_bande, xa, y, 2.f * m_k, xb, y, 2.f * m_k, 0xFF3A3A3A);
      if (x - r > xa) Flipper(m_bande, xa, y, 2.f * m_k, x, y, 2.f * m_k, IVOIRE);
      Flipper(m_bande, x - .5f, y, r + 5.f * m_k, x + .5f, y, r + 5.f * m_k, m_affiche ? 0xFF000000u : FOND);
      Bille(x, y, r);
      {
         const std::lock_guard<std::mutex> g(m_verrou);
         Ecrit(m_bande, m_petite, m_texte, m_w * 0.5f, m_affiche ? Bas(208) : Y(780), GRIS);
      }
      m_haut = 0;
      for (int j = y0; j < y1; j++)
         for (int i = 0; i < m_w; i++)
         {
            const int px = m_tour == 0 ? i : m_tour == 1 ? s->w - 1 - j : m_tour == 2 ? s->w - 1 - i : j;
            const int py = m_tour == 0 ? j : m_tour == 1 ? i : m_tour == 2 ? s->h - 1 - j : s->h - 1 - i;
            *(uint32_t*)((uint8_t*)s->pixels + (size_t)py * s->pitch + (size_t)px * 4) = m_bande[(size_t)(j - y0) * m_w + i];
         }
      SDL_UnlockSurface(s);
      SDL_UpdateWindowSurface(m_fen);
   }

   bool Ouvert() const { return m_fen != nullptr; }

   void Ferme()
   {
      if (m_petite) TTF_CloseFont(m_petite);
      m_petite = nullptr;
      if (m_ttf) TTF_Quit();
      m_ttf = false;
      if (m_fen) SDL_DestroyWindow(m_fen);
      m_fen = nullptr;
      m_but = 0.f;
      m_fond = {};
      m_bande = {};
   }

private:
   static constexpr uint32_t FOND = 0xFF161616, IVOIRE = 0xFFFFFFFF, GRIS = 0xFFA6A6A6;
   SDL_Window* m_fen = nullptr;
   TTF_Font* m_petite = nullptr;
   bool m_ttf = false, m_affiche = false;
   std::thread::id m_fil;
   bool m_francais = false;
   int m_tour = 0, m_w = 0, m_h = 0, m_haut = 0;
   float m_k = 1.f, m_vu = 0.f;
   std::atomic<float> m_but { 0.f };
   uint64_t m_dernier = 0, m_ouvert = 0;
   std::vector<uint32_t> m_fond, m_bande;
   std::mutex m_verrou;
   std::string m_texte;

   // La langue du système, comme le lanceur ; EPX_LANG=fr ou en force
   static bool EnFrancais()
   {
      if (const char* const v = std::getenv("EPX_LANG"); v && v[0])
         return v[0] == 'f' && v[1] == 'r';
      int n = 0;
      SDL_Locale** const l = SDL_GetPreferredLocales(&n);
      const bool fr = l && n > 0 && l[0]->language && std::string(l[0]->language) == "fr";
      SDL_free(l);
      return fr;
   }
   // Octets UTF-8 écrits en octal : le compilateur de Windows ne peut pas les relire dans une autre page de code
   static std::string Francais(const std::string& t)
   {
      static const char* const mots[][2] = {
         { "Creating Player...", "Ouverture de la table..." },
         { "Initializing Renderer...", "Pr\303\251paration de l'image..." },
         { "Initializing Physics...", "Pr\303\251paration de la physique..." },
         { "Loading Textures...", "Chargement des images..." },
         { "Initializing Visuals...", "Mise en place du d\303\251cor..." },
         { "Starting Game Scripts...", "D\303\251marrage du jeu..." },
         { "Preparing graphics...", "Pr\303\251paration des graphismes..." },
         { "Starting...", "C'est parti..." },
      };
      for (const auto& m : mots)
         if (t == m[0])
            return m[1];
      return t;
   }

   float Y(const float y) const { return m_h * 0.5f + (y - 540.f) * m_k; } // hauteur 1080 centrée, quel que soit l'écran

   float Bas(const float y) const { return (float)m_h - y * m_k; } // compté depuis le bas

   static uint32_t Melange(const uint32_t a, const uint32_t b, const float t)
   {
      uint32_t r = 0xFF000000u;
      for (int d = 0; d < 24; d += 8)
         r |= (uint32_t)std::lround((float)((a >> d) & 255) * (1.f - t) + (float)((b >> d) & 255) * t) << d;
      return r;
   }
   void Pose(std::vector<uint32_t>& im, const int x, const int y, const uint32_t c, const float a) const
   {
      const size_t i = (size_t)((ptrdiff_t)(y - m_haut) * m_w + x);
      if (a > 0.f && x >= 0 && x < m_w && y >= m_haut && i < im.size())
         im[i] = Melange(im[i], c, std::min(a, 1.f));
   }
   // Deux ronds reliés par leurs tangentes, bords lissés
   void Flipper(std::vector<uint32_t>& im, const float ax, const float ay, const float ra, const float bx, const float by, const float rb, const uint32_t c) const
   {
      const float l = std::hypot(bx - ax, by - ay), ux = (bx - ax) / l, uy = (by - ay) / l, b = (ra - rb) / l, a = std::sqrt(std::max(0.f, 1.f - b * b)), m = std::max(ra, rb) + 2.f;
      for (int y = (int)(std::min(ay, by) - m); y <= (int)(std::max(ay, by) + m); y++)
         for (int x = (int)(std::min(ax, bx) - m); x <= (int)(std::max(ax, bx) + m); x++)
         {
            const float dx = (float)x + .5f - ax, dy = (float)y + .5f - ay, v = dx * ux + dy * uy, u = std::fabs(dx * uy - dy * ux), k = a * v - b * u;
            const float d = k < 0.f ? std::hypot(u, v) - ra : k > a * l ? std::hypot(u, v - l) - rb : u * a + v * b - ra;
            Pose(im, x, y, c, .5f - d);
         }
   }
   void Bille(const float cx, const float cy, const float r)
   {
      for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
         for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++)
         {
            const float dx = ((float)x + .5f - cx) / r, dy = ((float)y + .5f - cy) / r, d = std::hypot(dx, dy);
            const float n = std::max(0.f, 1.f - std::hypot(dx + .35f, dy + .4f) / 1.35f);
            Pose(m_bande, x, y, Melange(0xFF606060, 0xFFFFFFFF, n * n), .5f - (d - 1.f) * r);
         }
   }
   // L'image au choix, en haut, entière, réduite par moyenne de surface ; du noir autour
   bool Affiche(const char* const fichier)
   {
      SDL_Surface* const b = IMG_Load(fichier);
      SDL_Surface* const s = b ? SDL_ConvertSurface(b, SDL_PIXELFORMAT_ARGB8888) : nullptr;
      if (b) SDL_DestroySurface(b);
      if (!s)
         return false;
      const float place = Bas(340), k = std::max((float)s->w / (float)m_w, (float)s->h / place);
      const int w = std::min(m_w, (int)std::lround((float)s->w / k)), h = std::min((int)place, (int)std::lround((float)s->h / k)), x0 = (m_w - w) / 2;
      std::fill(m_fond.begin(), m_fond.end(), 0xFF000000u);
      for (int y = 0; y < h; y++)
         for (int x = 0; x < w; x++)
         {
            const int ax = std::min(s->w - 1, (int)((float)x * k)), ay = std::min(s->h - 1, (int)((float)y * k)), bx = std::min(s->w, std::max(ax + 1, (int)((float)(x + 1) * k))), by = std::min(s->h, std::max(ay + 1, (int)((float)(y + 1) * k)));
            uint32_t c[3] = {};
            for (int j = ay; j < by; j++)
               for (int i = ax; i < bx; i++)
                  for (int d = 0; d < 3; d++)
                     c[d] += (((const uint32_t*)((const uint8_t*)s->pixels + (size_t)j * s->pitch))[i] >> (d * 8)) & 255;
            const uint32_t n = (uint32_t)((bx - ax) * (by - ay));
            m_fond[(size_t)y * m_w + x0 + x] = 0xFF000000u | (c[2] / n) << 16 | (c[1] / n) << 8 | c[0] / n;
         }
      SDL_DestroySurface(s);
      return true;
   }
   // Le logo (assets/epx/logo.png, blanc sur transparent), réduit par moyenne de surface : net à toutes les tailles
   void Logo(const std::filesystem::path& fichier)
   {
      SDL_Surface* const b = IMG_Load((const char*)fichier.u8string().c_str());
      SDL_Surface* const s = b ? SDL_ConvertSurface(b, SDL_PIXELFORMAT_ARGB8888) : nullptr;
      if (b) SDL_DestroySurface(b);
      if (!s)
         return;
      const float w = std::min(860.f * m_k, m_w * 0.86f), k = (float)s->w / w, h = (float)s->h / k;
      const int x0 = (int)(m_w * 0.5f - w * 0.5f), y0 = (int)(Y(420) - h * 0.5f);
      for (int y = 0; y < (int)h; y++)
         for (int x = 0; x < (int)w; x++)
         {
            const int ax = (int)((float)x * k), ay = (int)((float)y * k), bx = std::min(s->w, std::max(ax + 1, (int)((float)(x + 1) * k))), by = std::min(s->h, std::max(ay + 1, (int)((float)(y + 1) * k)));
            uint32_t somme = 0;
            for (int j = ay; j < by; j++)
               for (int i = ax; i < bx; i++)
                  somme += ((const uint32_t*)((const uint8_t*)s->pixels + (size_t)j * s->pitch))[i] >> 24;
            Pose(m_fond, x0 + x, y0 + y, IVOIRE, (float)somme / (255.f * (float)((bx - ax) * (by - ay))));
         }
      SDL_DestroySurface(s);
   }
   void Ecrit(std::vector<uint32_t>& im, TTF_Font* const f, const std::string& t, const float cx, const float cy, const uint32_t c) const
   {
      SDL_Surface* const b = f && !t.empty() ? TTF_RenderText_Blended(f, t.c_str(), 0, SDL_Color { 255, 255, 255, 255 }) : nullptr;
      if (!b)
         return;
      if (SDL_Surface* const s = SDL_ConvertSurface(b, SDL_PIXELFORMAT_ARGB8888); s)
      {
         const int x0 = (int)(cx - (float)s->w * .5f), y0 = (int)(cy - (float)s->h * .5f);
         for (int y = 0; y < s->h; y++)
            for (int x = 0; x < s->w; x++)
               Pose(im, x0 + x, y0 + y, c, (float)(((const uint32_t*)((const uint8_t*)s->pixels + (size_t)y * s->pitch))[x] >> 24) / 255.f);
         SDL_DestroySurface(s);
      }
      SDL_DestroySurface(b);
   }
};
