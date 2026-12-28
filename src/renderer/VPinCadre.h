// license:GPLv3+
// VPin : afficheur intégré au fronton.
// Une seule fenêtre : l'illustration, puis l'afficheur, puis un cadre transparent qui les fond l'un dans l'autre.
// VPIN_CADRE = dossier de la table contenant cadre.png et cadre.txt (outil cadres/). Dossier absent ou abîmé : rien ne change.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>

class VPinCadre final
{
public:
   struct Rect { float x = 0.f, y = 0.f, w = 0.f, h = 0.f; };

   // nullptr s'il n'y a pas de cadre utilisable
   static VPinCadre* Get()
   {
      static VPinCadre cadre;
      return cadre.m_image ? &cadre : nullptr;
   }

   // Avancement du fondu (0 : fronton plein écran, 1 : cadre posé)
   float Avance(const bool afficheurVivant)
   {
      const auto maintenant = std::chrono::steady_clock::now();
      const float dt = std::min(std::chrono::duration<float>(maintenant - m_dernier).count(), 0.05f);
      m_dernier = maintenant;
      m_temps = std::clamp(m_temps + (afficheurVivant ? dt : -dt) / 0.8f, 0.f, 1.f);
      return m_temps * m_temps * (3.f - 2.f * m_temps);
   }

   // Repère de l'illustration ou de l'afficheur dans la fenêtre (0..1), à donner au contexte de rendu
   Matrix3D Repere(const Rect& r) const
   {
      Matrix3D m = Matrix3D::MatrixIdentity();
      m._11 = r.w / m_ecran.w;
      m._22 = r.h / m_ecran.h;
      m._41 = r.x / m_ecran.w;
      m._42 = r.y / m_ecran.h;
      return m;
   }

   Rect Art(const float t) const
   {
      return { m_art.x * t, m_art.y * t, lerp(m_ecran.w, m_art.w, t), lerp(m_ecran.h, m_art.h, t) };
   }

   bool TrouDepasse() const { return m_trou.w > m_dmd.w || m_trou.h > m_dmd.h; }

   void Noir(RenderDevice* const rd, const Rect& r, const float alpha) const { Dessine(rd, m_noir, r, { 0.f, 0.f, 1.f, 1.f }, alpha); }
   void Fond(RenderDevice* const rd, const Rect& r) const { Dessine(rd, m_fond, r, { 0.f, 0.f, 1.f, 1.f }, 1.f); }

   // Le cadre, en quatre bandes : la grande zone vide au milieu de l'illustration n'est pas dessinée
   void Cadre(RenderDevice* const rd, const float alpha) const
   {
      const Rect& v = m_vide;
      Bande(rd, { 0.f, 0.f, m_ecran.w, v.y }, alpha);
      Bande(rd, { 0.f, v.y, v.x, v.h }, alpha);
      Bande(rd, { v.x + v.w, v.y, m_ecran.w - v.x - v.w, v.h }, alpha);
      Bande(rd, { 0.f, v.y + v.h, m_ecran.w, m_ecran.h - v.y - v.h }, alpha);
   }

   Rect m_ecran, m_art, m_dmd, m_trou, m_vide;
   std::shared_ptr<BaseTexture> m_fond;

private:
   VPinCadre()
   {
      const char* const chemin = std::getenv("VPIN_CADRE");
      if (chemin == nullptr || chemin[0] == '\0')
         return;
      const std::filesystem::path dossier(chemin);
      std::ifstream f(dossier / "cadre.txt");
      std::string cle;
      Rect r;
      while (f >> cle)
      {
         if (cle == "ecran")
         {
            f >> m_ecran.w >> m_ecran.h;
            continue;
         }
         if (!(f >> r.x >> r.y >> r.w >> r.h))
            break;
         if (cle == "art") m_art = r;
         else if (cle == "dmd") m_dmd = r;
         else if (cle == "trou") m_trou = r;
         else if (cle == "vide") m_vide = r;
      }
      const auto dedans = [this](const Rect& a) { return a.w >= 1.f && a.h >= 1.f && a.x >= 0.f && a.y >= 0.f && a.x + a.w <= m_ecran.w && a.y + a.h <= m_ecran.h; };
      if (m_ecran.w < 1.f || m_ecran.h < 1.f || m_art.w < 1.f || m_art.h < 1.f || !dedans(m_dmd) || !dedans(m_trou))
      {
         PLOGE << "VPin : cadre.txt absent ou invalide dans " << dossier.string();
         return;
      }
      if (!dedans(m_vide))
         m_vide = {};
      std::error_code ec;
      std::shared_ptr<BaseTexture> image = std::filesystem::exists(dossier / "cadre.png", ec) ? BaseTexture::CreateFromFile(dossier / "cadre.png") : nullptr;
      if (image == nullptr || image->IsOpaque() || (float)image->width() != m_ecran.w || (float)image->height() != m_ecran.h)
      {
         PLOGE << "VPin : cadre.png absent ou invalide dans " << dossier.string();
         return;
      }
      if (std::filesystem::exists(dossier / "fond.jpg", ec))
         m_fond = BaseTexture::CreateFromFile(dossier / "fond.jpg");
      m_noir = BaseTexture::Create(8, 8, BaseTexture::SRGB);
      if (m_noir == nullptr)
         return;
      memset(m_noir->data(), 0, 8 * 8 * 3);
      m_noir->SetIsOpaque(true);
      m_image = image;
      PLOGI << "VPin : cadre " << dossier.string();
   }

   void Bande(RenderDevice* const rd, const Rect& r, const float alpha) const
   {
      if (r.w >= 1.f && r.h >= 1.f)
         Dessine(rd, m_image, r, { r.x / m_ecran.w, r.y / m_ecran.h, r.w / m_ecran.w, r.h / m_ecran.h }, alpha);
   }

   void Dessine(RenderDevice* const rd, const std::shared_ptr<BaseTexture>& tex, const Rect& r, const Rect& uv, const float alpha) const
   {
      rd->ResetRenderState();
      rd->SetRenderState(RenderState::ZWRITEENABLE, RenderState::RS_FALSE);
      rd->SetRenderState(RenderState::ZENABLE, RenderState::RS_FALSE);
      rd->SetRenderState(RenderState::SRCBLEND, RenderState::SRC_ALPHA);
      rd->SetRenderState(RenderState::DESTBLEND, RenderState::INVSRC_ALPHA);
      rd->SetRenderState(RenderState::BLENDOP, RenderState::BLENDOP_ADD);
      rd->SetRenderState(RenderState::ALPHABLENDENABLE, (alpha < 1.f || !tex->IsOpaque()) ? RenderState::RS_TRUE : RenderState::RS_FALSE);
      rd->m_basicShader->SetVector(SHADER_staticColor_Alpha, 1.f, 1.f, 1.f, alpha);
      const bool exact = (float)rd->GetCurrentRenderTarget()->GetWidth() == m_ecran.w && (float)rd->GetCurrentRenderTarget()->GetHeight() == m_ecran.h;
      rd->m_basicShader->SetTexture(SHADER_tex_base_color, tex.get(), true, exact ? SamplerFilter::SF_NONE : SamplerFilter::SF_BILINEAR);
      const float x1 = r.x / m_ecran.w, y1 = r.y / m_ecran.h, x2 = (r.x + r.w) / m_ecran.w, y2 = (r.y + r.h) / m_ecran.h;
      const Vertex3D_NoTex2 v[4] = { //
         { x2, y1, 0.f, 0.f, 0.f, 1.f, uv.x + uv.w, uv.y }, //
         { x2, y2, 0.f, 0.f, 0.f, 1.f, uv.x + uv.w, uv.y + uv.h }, //
         { x1, y1, 0.f, 0.f, 0.f, 1.f, uv.x, uv.y }, //
         { x1, y2, 0.f, 0.f, 0.f, 1.f, uv.x, uv.y + uv.h } };
      rd->m_basicShader->SetTechnique(SHADER_TECHNIQUE_unshaded_with_texture);
      rd->DrawTexturedQuad(rd->m_basicShader, v, true, 0.f);
      if (alpha != 1.f)
         rd->m_basicShader->SetVector(SHADER_staticColor_Alpha, 1.f, 1.f, 1.f, 1.f);
   }

   std::shared_ptr<BaseTexture> m_image, m_noir;
   std::chrono::steady_clock::time_point m_dernier = std::chrono::steady_clock::now();
   float m_temps = 0.f;
};
