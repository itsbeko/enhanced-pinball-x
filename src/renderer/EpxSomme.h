// license:GPLv3+
// EpxSomme.h : somme des lampes (mode performance, partie 64). Mesure le 28 12 2026 : 98 % du prix d'une image lente est la surface peinte,
// et 85 % de ces couches n'avaient pas change, surtout des lampes empilees au meme endroit. Une suite de lampes est gardee deja additionnee ;
// une lampe qui varie n'y ajoute que sa difference, puis la somme est posee d'un coup.
#pragma once
#include "VPin.h"
#include "EpxRect.h"
#include "RenderDevice.h"
#include "RenderTarget.h"
#include "RenderCommand.h"
#include "EpxShaders.h"

struct EpxSommeTravail
{
   struct Dessin { const RenderCommand* cmd; float m, i0, i1; vector<EpxRect> rects; };
   bgfx::FrameBufferHandle cible = BGFX_INVALID_HANDLE;
   bgfx::TextureHandle image[2] { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
   vector<EpxRect> vide, pose;
   vector<Dessin> dessins;
};

class EpxSomme final
{
public:
   static const uint8_t* Valeur(const RenderCommand* const c, const ShaderUniforms u) { const ShaderState* const s = c->m_shaderState; return s->m_stateOffsets[u] < 0 ? nullptr : s->m_state.data() + s->m_stateOffsets[u]; }
   static void Fait(const EpxSommeTravail& t, const RenderCommand* const premiere)
   {
      struct Outils
      {
         bgfx::ProgramHandle lampe, vide, pose;
         bgfx::UniformHandle mat, cam, centre, loin, pres, forces, image, image2;
         bgfx::VertexLayout forme;
         Outils()
         {
            const auto s = [](const uint8_t* const d, const uint32_t n) { return bgfx::createShader(bgfx::copy(d, n)); };
            lampe = bgfx::createProgram(s(vs_epx_lampe, sizeof(vs_epx_lampe)), s(fs_epx_lampe, sizeof(fs_epx_lampe)), true);
            vide = bgfx::createProgram(s(vs_epx_copie, sizeof(vs_epx_copie)), s(fs_epx_vide, sizeof(fs_epx_vide)), true);
            pose = bgfx::createProgram(s(vs_epx_copie, sizeof(vs_epx_copie)), s(fs_epx_pose, sizeof(fs_epx_pose)), true);
            mat = bgfx::createUniform("u_epxMat", bgfx::UniformType::Mat4);
            cam = bgfx::createUniform("u_epxCam", bgfx::UniformType::Vec4);
            centre = bgfx::createUniform("u_epxCentre", bgfx::UniformType::Vec4);
            loin = bgfx::createUniform("u_epxLoin", bgfx::UniformType::Vec4);
            pres = bgfx::createUniform("u_epxPres", bgfx::UniformType::Vec4);
            forces = bgfx::createUniform("u_epxForces", bgfx::UniformType::Vec4);
            image = bgfx::createUniform("s_epxCouleur", bgfx::UniformType::Sampler);
            image2 = bgfx::createUniform("s_epxProfondeur", bgfx::UniformType::Sampler);
            forme.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).end();
         }
      };
      static const Outils o;
      RenderDevice* const rd = premiere->m_rd;
      RenderTarget* const scene = RenderTarget::GetCurrentRenderTarget();
      RenderState rs = premiere->m_renderState;
      rs.Apply(rd);
      const uint64_t etat = rd->m_bgfxState;
      if (!t.vide.empty() || !t.dessins.empty())
      {
         rd->NextView();
         bgfx::setViewFrameBuffer(rd->m_activeViewId, t.cible);
         bgfx::setViewRect(rd->m_activeViewId, 0, 0, (uint16_t)scene->GetWidth(), (uint16_t)scene->GetHeight());
         if (Carres(t.vide, scene, o.forme))
         {
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
            bgfx::submit(rd->m_activeViewId, o.vide);
         }
         for (const EpxSommeTravail::Dessin& d : t.dessins)
            Lampe(rd, d, d.m, etat, o.lampe, o.mat, o.cam, o.centre, o.loin, o.pres, o.forces);
         RenderTarget::OnFrameFlushed(); // oblige a rouvrir une vue sur la scene
         scene->Activate();
      }
      if (Carres(t.pose, scene, o.forme))
      {
         bgfx::setTexture(0, o.image, t.image[0], BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
         bgfx::setTexture(1, o.image2, t.image[1], BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
         bgfx::setState((etat & (BGFX_STATE_BLEND_MASK | BGFX_STATE_BLEND_EQUATION_MASK)) | BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
         bgfx::submit(rd->m_activeViewId, o.pose);
      }
   }

private:
   static bool Carres(const vector<EpxRect>& rects, const RenderTarget* const vers, const bgfx::VertexLayout& forme)
   {
      const uint32_t n = (uint32_t)rects.size() * 6;
      if (n == 0) return false;
      bgfx::TransientVertexBuffer tvb;
      bgfx::allocTransientVertexBuffer(&tvb, n, forme);
      float* v = (float*)tvb.data;
      const float w = 2.f / (float)vers->GetWidth(), h = 2.f / (float)vers->GetHeight();
      for (const EpxRect& r : rects)
      {
         const float x0 = r.x * w - 1.f, x1 = (r.x + r.w) * w - 1.f, y0 = 1.f - r.y * h, y1 = 1.f - (r.y + r.h) * h;
         for (const float f : { x0, y0, x1, y0, x0, y1, x0, y1, x1, y0, x1, y1 }) *v++ = f;
      }
      bgfx::setVertexBuffer(0, &tvb);
      return true;
   }
   static void Lampe(RenderDevice* const rd, const EpxSommeTravail::Dessin& d, const float m, const uint64_t etat, const bgfx::ProgramHandle prog, const bgfx::UniformHandle mat, const bgfx::UniformHandle cam,
      const bgfx::UniformHandle centre, const bgfx::UniformHandle loin, const bgfx::UniformHandle pres, const bgfx::UniformHandle forces)
   {
      if (d.rects.empty()) return;
      const RenderCommand* const c = d.cmd;
      c->m_mb->bind(); // envoie les sommets s'ils attendent
      const auto vb = c->m_mb->m_vb;
      const auto ib = c->m_mb->m_ib;
      if (ib)
      {
         const unsigned int debut = ib->GetIndexOffset() + c->m_startIndex;
         if (ib->m_isStatic) bgfx::setIndexBuffer(ib->GetStaticBuffer(), debut, c->m_indicesCount);
         else bgfx::setIndexBuffer(ib->GetDynamicBuffer(), debut, c->m_indicesCount);
      }
      const uint32_t depart = ib ? 0 : vb->GetVertexOffset(), combien = ib ? UINT32_MAX : c->m_indicesCount;
      if (vb->m_isStatic) bgfx::setVertexBuffer(0, vb->GetStaticBuffer(), depart, combien);
      else bgfx::setVertexBuffer(0, vb->GetDynamicBuffer(), depart, combien);
      bgfx::setUniform(mat, Valeur(c, SHADER_matRotViewProj));
      bgfx::setUniform(cam, Valeur(c, SHADER_cameraPosWorld));
      bgfx::setUniform(centre, Valeur(c, SHADER_lightCenter_maxRange));
      bgfx::setUniform(loin, Valeur(c, SHADER_lightColor2_falloff_power));
      float p[4]; memcpy(p, Valeur(c, SHADER_lightColor_intensity), 12); p[3] = m;
      const float f[4] { d.i0, d.i1, 0.f, 0.f };
      bgfx::setUniform(pres, p);
      bgfx::setUniform(forces, f);
      bgfx::setState((etat & (BGFX_STATE_DEPTH_TEST_MASK | BGFX_STATE_CULL_MASK | BGFX_STATE_FRONT_CCW)) | BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE)
         | (c->m_primitiveType == RenderDevice::TRIANGLESTRIP ? BGFX_STATE_PT_TRISTRIP : 0));
      for (size_t i = 0; i < d.rects.size(); i++)
      {
         bgfx::setScissor(d.rects[i].x, d.rects[i].y, d.rects[i].w, d.rects[i].h);
         bgfx::submit(rd->m_activeViewId, prog, 0, i + 1 < d.rects.size() ? BGFX_DISCARD_NONE : BGFX_DISCARD_ALL);
      }
   }
};
