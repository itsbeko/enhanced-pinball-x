// license:GPLv3+
// EPX : le calcul principal des matières, sans les options qu'une pièce n'utilise pas.
// Le calcul de VPX les garde toutes et les teste à chaque pixel : il est si gros que beaucoup de puces ne le traitent plus que par
// petits paquets de pixels. Ici, même source et mêmes formules (pose_matieres.py), mais les options sont des constantes : on les écrit
// dans le programme compilé, et le pilote retire ce qui ne sert pas. Une version par combinaison rencontrée, créée à la demande.
// EPX_MATIERES=0 coupe.
#pragma once

#include "VPin.h"
#include "Shader.h"
#include "EpxShaders.h"
#include "EpxPrepa.h"
#include "unordered_dense.h"
#include <cstring>
#include <span>

class EpxMatiere final
{
public:
   inline static bool s_permis = false; // jamais pendant la preuve ni les images fixes préparées au chargement

   // Au chargement : ce programme utilise-t-il le calcul principal ?
   static void Note(const bgfx::ProgramHandle p, const bgfx::EmbeddedShader* const integres, const char* const vs, const char* const fs)
   {
      static const std::pair<const char*, std::span<const uint8_t>> connus[] = {
         { "fs_basic_tex_noat_noclip", epx_basic_tex_noat_noclip }, { "fs_basic_tex_at_noclip", epx_basic_tex_at_noclip }, { "fs_basic_notex_noat_noclip", epx_basic_notex_noat_noclip },
         { "fs_basic_tex_noat_clip", epx_basic_tex_noat_clip }, { "fs_basic_tex_at_clip", epx_basic_tex_at_clip }, { "fs_basic_notex_noat_clip", epx_basic_notex_noat_clip } };
      if (s_programmes.size() <= p.idx)
         s_programmes.resize((size_t)p.idx + 1);
      s_programmes[p.idx] = {};
      if (bgfx::getRendererType() != bgfx::RendererType::Vulkan)
         return;
      for (const auto& [nom, code] : connus)
         if (strcmp(nom, fs) == 0)
            s_programmes[p.idx] = Programme { integres, vs, code, {}, nom };
   }

   static bgfx::ProgramHandle Choix(const bgfx::ProgramHandle p, const ShaderState* const s)
   {
      static const bool actif = VPin::On("EPX_MATIERES");
      if (!actif || !s_permis || p.idx >= s_programmes.size() || s_programmes[p.idx].code.empty())
         return p;
      Programme& g = s_programmes[p.idx];
      const uint32_t o = Options(s);
      if (const auto it = g.versions.find(o); it != g.versions.end())
         return it->second;
      const bgfx::ProgramHandle neuf = Cree(g, o);
      g.versions[o] = bgfx::isValid(neuf) ? neuf : p;
      EpxPrepa::Retient(g.nom, o);
      return g.versions[o];
   }

   // Sous l'écran de démarrage : les versions déjà rencontrées
   static void Prepare(const std::string& nom, const uint32_t o)
   {
      static const bool actif = VPin::On("EPX_MATIERES");
      for (size_t i = 0; actif && i < s_programmes.size(); i++)
         if (Programme& g = s_programmes[i]; !g.code.empty() && nom == g.nom && !g.versions.contains(o))
            if (const bgfx::ProgramHandle neuf = Cree(g, o); bgfx::isValid(neuf))
               g.versions[o] = neuf;
   }

private:
   struct Programme
   {
      const bgfx::EmbeddedShader* integres = nullptr;
      const char* vs = nullptr;
      std::span<const uint8_t> code;
      ankerl::unordered_dense::map<uint32_t, bgfx::ProgramHandle> versions;
      const char* nom = nullptr;
   };
   inline static vector<Programme> s_programmes;

   static const float* Valeur(const ShaderState* const s, const ShaderUniforms u) { return s->m_stateOffsets[u] < 0 ? nullptr : (const float*)(s->m_state.data() + s->m_stateOffsets[u]); }

   // Les mêmes tests que fs_basic.sc et material.sh. Une valeur absente laisse le test d'origine dans le calcul, ou vaut 0 comme lui.
   static uint32_t Options(const ShaderState* const s)
   {
      uint32_t o = 0;
      if (const float* const v = Valeur(s, SHADER_u_basic_shade_mode)) o |= (v[0] != 0.f ? 1 : 0) | (v[1] != 0.f ? 2 : 0) | (v[2] != 0.f ? 4 : 0) | (v[3] != 0.f ? 8 : 0);
      if (const float* const v = Valeur(s, SHADER_objectSpaceNormalMap); v && (o & 2)) o |= *(const int*)v != 0 ? 16 : 0;
      if (const float* const v = Valeur(s, SHADER_mirrorNormal_factor)) o |= v[3] > 0.f ? 32 : 0;
      if (const float* const v = Valeur(s, SHADER_lightCenter_doShadow)) o |= v[3] != 0.f ? 64 : 0;
      if (const float* const v = Valeur(s, SHADER_fDisableLighting_top_below)) o |= (v[0] == 1.f ? 128 : v[0] == 0.f ? 256 : 0) | (v[1] == 1.f ? 512 : v[1] == 0.f ? 1024 : 0);
      if (const float* const v = Valeur(s, SHADER_cGlossy_ImageLerp)) o |= v[0] == 0.f && v[1] == 0.f && v[2] == 0.f ? 2048 : 0;
      if (const float* const v = Valeur(s, SHADER_cClearcoat_EdgeAlpha)) o |= v[0] == 0.f && v[1] == 0.f && v[2] == 0.f ? 4096 : 0;
      if (const float* const v = Valeur(s, SHADER_basicLightEmission)) o |= v[0] == 0.f && v[1] == 0.f && v[2] == 0.f && v[4] == 0.f && v[5] == 0.f && v[6] == 0.f ? 8192 : 0;
      static const bool sabote = VPin::Nombre("EPX_SABOTE", 0) == 3; // témoin : les reflets oubliés, la preuve doit le voir
      return sabote ? o & ~32u : o;
   }

   static bgfx::ProgramHandle Cree(const Programme& g, const uint32_t options)
   {
      static constexpr uint32_t marque = 0x45505801u;
      const bgfx::Memory* const m = bgfx::copy(g.code.data(), (uint32_t)g.code.size());
      bool fait = false;
      for (uint32_t i = 0; i + 4 <= m->size && !fait; i++)
         if (memcmp(m->data + i, &marque, 4) == 0)
         {
            memcpy(m->data + i, &options, 4);
            fait = true;
         }
      const uint64_t t = usec();
      const bgfx::ShaderHandle v = bgfx::createEmbeddedShader(g.integres, bgfx::getRendererType(), g.vs), f = bgfx::createShader(m);
      const bgfx::ProgramHandle p = fait && bgfx::isValid(v) && bgfx::isValid(f) ? bgfx::createProgram(v, f, true) : bgfx::ProgramHandle BGFX_INVALID_HANDLE;
      PLOGI << "EPX matiere : version " << options << " de " << g.vs << (bgfx::isValid(p) ? "" : " REFUSEE") << ", " << usec() - t << " us";
      return p;
   }
};
