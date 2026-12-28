// license:GPLv3+
// EPX : recopie par morceaux d'une image calculée vers une autre, couleur et profondeur en un seul dessin.
// Une copie ordinaire oblige la puce à décompresser l'image entière et à tout attendre entre deux morceaux.
#pragma once

#include "VPin.h"
#include "EpxRect.h"
#include "RenderDevice.h"
#include "RenderTarget.h"
#include "EpxShaders.h"

class EpxCopie final
{
public:
   static bool Fait(RenderDevice* const rd, RenderTarget* const de, RenderTarget* const vers, const bool profondeur, const vector<EpxRect>& rects)
   {
      static const bool actif = VPin::On("EPX_COPIE") && bgfx::getRendererType() == bgfx::RendererType::Vulkan;
      if (!actif || de->GetWidth() != vers->GetWidth() || de->GetHeight() != vers->GetHeight() || de->IsMSAA() || vers->IsMSAA() || de->m_nLayers != 1 || vers->m_nLayers != 1 || RenderTarget::GetCurrentRenderTarget() != vers
         || (profondeur && (!de->HasDepth() || !vers->HasDepth())))
         return false;
      if (rects.empty())
         return true;
      static bgfx::ProgramHandle prog[2];
      static bgfx::UniformHandle sc, sp;
      static bgfx::VertexLayout forme;
      static bool pret = false;
      if (!pret)
      {
         pret = true;
         const auto shader = [](const uint8_t* const d, const uint32_t n) { return bgfx::createShader(bgfx::copy(d, n)); };
         for (int i = 0; i < 2; i++)
            prog[i] = bgfx::createProgram(shader(vs_epx_copie, sizeof(vs_epx_copie)), i ? shader(fs_epx_copie_p, sizeof(fs_epx_copie_p)) : shader(fs_epx_copie, sizeof(fs_epx_copie)), true);
         sc = bgfx::createUniform("s_epxCouleur", bgfx::UniformType::Sampler);
         sp = bgfx::createUniform("s_epxProfondeur", bgfx::UniformType::Sampler);
         forme.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).end();
      }
      const uint32_t n = (uint32_t)rects.size() * 6;
      if (bgfx::getAvailTransientVertexBuffer(n, forme) < n)
         return false;
      bgfx::TransientVertexBuffer tvb;
      bgfx::allocTransientVertexBuffer(&tvb, n, forme);
      float* v = (float*)tvb.data;
      const float w = 2.f / (float)vers->GetWidth(), h = 2.f / (float)vers->GetHeight();
      for (const EpxRect& r : rects)
      {
         const float x0 = r.x * w - 1.f, x1 = (r.x + r.w) * w - 1.f, y0 = 1.f - r.y * h, y1 = 1.f - (r.y + r.h) * h;
         for (const float f : { x0, y0, x1, y0, x0, y1, x0, y1, x1, y0, x1, y1 })
            *v++ = f;
      }
      constexpr uint32_t s = BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP;
      bgfx::setVertexBuffer(0, &tvb);
      bgfx::setTexture(0, sc, de->EpxTexture(), s);
      if (profondeur)
         bgfx::setTexture(1, sp, de->EpxProfondeur(), s);
      bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | (profondeur ? BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_ALWAYS : 0));
      bgfx::submit(rd->m_activeViewId, prog[profondeur ? 1 : 0]);
      return true;
   }
};
