// license:GPLv3+
// VPin : calque automatique.
// VPX redessine à chaque image tous les objets « dynamiques », même ceux dont rien n'a changé. Ici, un objet opaque dont
// le dessin est strictement identique depuis un moment (matrices, matière, textures, éclairage...) est dessiné une fois dans
// une copie du décor fixe (couleur + profondeur) ; l'image part ensuite de cette copie au lieu du décor seul. Au moindre
// changement d'un objet mémorisé, le calque est refait dans l'image même : le résultat affiché reste le même.
// Sert à la scène principale et aux reflets. VPIN_COUCHE=0 le coupe, VPIN_JOURNAL=1 écrit des statistiques.
#pragma once

#include "VPin.h"
#include "RenderPass.h"
#include "RenderCommand.h"
#include "RenderDevice.h"
#include "RenderTarget.h"
#include "Shader.h"
#include "Sampler.h"
#include "unordered_dense.h"

class VPinCouche final
{
public:
   typedef std::vector<RenderPass*>::iterator Iter;

   // À appeler avant le tri des passes : le décor fixe vient-il d'être redessiné ?
   void DebutImage(const vector<RenderPass*>& passes)
   {
      if (!VPin::Couche() || m_calques.empty())
         return;
      for (const RenderPass* pass : passes)
         if (const auto it = m_calques.find(pass->m_rt); it != m_calques.end())
            it->second->Oublie();
   }

   // Après le tri des commandes d'une passe : retire ce qui est déjà dans le calque
   template <class NouvellePasse, class NouvelleCommande>
   Iter Applique(std::vector<RenderPass*>& passes, Iter itPass, NouvellePasse nouvellePasse, NouvelleCommande nouvelleCommande)
   {
      RenderPass* const pass = *itPass;
      vector<RenderCommand*>& cmds = pass->m_commands;
      if (!VPin::Couche() || cmds.size() < 3 || pass->m_singleLayerRendering >= 0)
         return itPass;
      RenderCommand* const copie = cmds[0];
      if (copie->m_command != RenderCommand::RC_COPY || !copie->m_copyColor || !copie->m_copyDepth || copie->m_copyTo != pass->m_rt || copie->m_copySrcRect.z != -1.f
         || copie->m_copySrcRect.x != -1.f || copie->m_copyDstRect.x != -1.f || copie->m_copyDstRect.z != -1.f || copie->m_copyFrom->IsMSAA() || !copie->m_copyFrom->HasDepth()
         || copie->m_copyFrom->m_nLayers != 1)
         return itPass;

      RenderTarget* const decor = copie->m_copyFrom;
      std::unique_ptr<Calque>& ptr = m_calques[decor];
      if (!ptr)
         ptr = std::make_unique<Calque>();
      Calque& c = *ptr;
      c.image++;

      // 1. Reconnaître chaque dessin
      m_choix.assign(cmds.size(), nullptr);
      bool barriere = false, refaire = false;
      unsigned int opaques = 0, candidats = 0;
      for (size_t i = 1; i < cmds.size(); i++)
      {
         RenderCommand* const cmd = cmds[i];
         if (cmd->m_dependency != nullptr || (cmd->IsDrawCommand() && cmd->IsTransparent()))
            break; // au-delà, l'ordre de dessin compte
         if (!cmd->IsDrawCommand())
         {
            barriere = true;
            continue;
         }
         opaques++;
         // Un dessin dont l'ordre compte (plateau des anciennes tables, trous) et qui reste hors du calque bloque les suivants.
         // Un reflet ajouté sans écrire la profondeur ne bloque rien : le test de profondeur donne le même résultat plus tard.
         const RenderState& etat = cmd->m_renderState;
         const bool ordonne = etat.GetRenderState(RenderState::ZENABLE) != RenderState::RS_TRUE || etat.GetRenderState(RenderState::ZFUNC) != RenderState::Z_LESSEQUAL
            || (fabsf(cmd->GetDepth()) > 50000.f && etat.GetRenderState(RenderState::ZWRITEENABLE) == RenderState::RS_TRUE);
         const int refus = barriere ? 0 : Refus(cmd);
         if (barriere || refus != 0)
         {
            c.refus[refus]++;
            barriere |= ordonne;
            continue;
         }
         uint64_t cle = Melange(Melange((uint64_t)(uintptr_t)cmd->m_mb.get(), ((uint64_t)cmd->m_startIndex << 32) | cmd->m_indicesCount),
            ((uint64_t)cmd->m_renderState.m_state << 32) ^ ((uint64_t)cmd->GetShaderState()->GetTechnique() << 8) ^ (uint64_t)cmd->m_primitiveType);
         Objet* o = &c.objets[cle];
         while (o->vu == c.image) // même maillage dessiné plusieurs fois dans l'image
            o = &c.objets[++cle];
         o->vu = c.image;
         const uint64_t empreinte = Empreinte(cmd);
         if (o->empreinte != empreinte)
         {
            if (o->empreinte != 0)
               o->changements++;
            o->empreinte = empreinte;
            o->depuis = c.image;
            if (o->dedans)
            {
               o->dedans = false;
               refaire = true;
            }
         }
         else if (!o->dedans && c.image - o->depuis > (45ull << min(o->changements, 8u)))
            candidats++;
         if (ordonne && !o->dedans && c.image - o->depuis <= (45ull << min(o->changements, 8u)))
            barriere = true;
         m_choix[i] = o;
      }

      // 2. Un objet mémorisé a disparu
      for (auto& [k, o] : c.objets)
         if (o.dedans && o.vu != c.image)
         {
            o.dedans = false;
            o.changements++;
            o.empreinte = 0;
            refaire = true;
         }

      // 3. Ajouter les objets devenus stables, par lots
      if (candidats > 0 && (refaire || c.image - c.refait > 30))
      {
         refaire = true;
         for (Objet* o : m_choix)
            if (o && !o->dedans && c.image - o->depuis > (45ull << min(o->changements, 8u)))
               o->dedans = true;
      }

      unsigned int memorises = 0;
      for (const Objet* o : m_choix)
         memorises += (o && o->dedans) ? 1 : 0;
      Journal(c, pass, (unsigned int)cmds.size(), opaques, memorises, refaire);
      if (memorises == 0)
         return itPass;

      if (!c.rt || c.rt->GetWidth() != decor->GetWidth() || c.rt->GetHeight() != decor->GetHeight())
      {
         c.rt = std::make_unique<RenderTarget>(decor->GetRenderDevice(), decor->m_type, "VPin calque"s, decor->GetWidth(), decor->GetHeight(), decor->GetColorFormat(), true, 1,
            "VPin : calque impossible a creer");
         refaire = true;
      }

      // 4. Répartir les dessins
      RenderPass* const cote = nouvellePasse(refaire ? "VPin calque"s : "VPin deja dessine"s, c.rt.get());
      if (refaire)
      {
         c.refait = c.image;
         c.nRefaits++;
         RenderCommand* const depart = nouvelleCommande();
         depart->SetCopy(decor, c.rt.get(), true, true);
         depart->m_dependency = nullptr;
         cote->m_commands.push_back(depart);
      }
      copie->m_copyFrom = c.rt.get();
      size_t n = 1;
      for (size_t i = 1; i < cmds.size(); i++)
      {
         if (m_choix[i] && m_choix[i]->dedans)
            cote->m_commands.push_back(cmds[i]);
         else
            cmds[n++] = cmds[i];
      }
      cmds.resize(n);
      if (refaire)
         itPass = passes.insert(itPass, cote) + 1; // sinon la passe n'est pas exécutée, ses commandes sont juste recyclées
      return itPass;
   }

private:
   struct Objet
   {
      uint64_t empreinte = 0;
      uint64_t vu = 0;
      uint64_t depuis = 0;
      unsigned int changements = 0;
      bool dedans = false;
   };
   struct Calque
   {
      ankerl::unordered_dense::segmented_map<uint64_t, Objet> objets; // adresses stables
      std::unique_ptr<RenderTarget> rt;
      uint64_t image = 0, refait = 0;
      unsigned int nRefaits = 0;
      unsigned int refus[8] = {};
      void Oublie()
      {
         for (auto& [k, o] : objets)
         {
            o.dedans = false;
            o.depuis = image;
         }
      }
   };

   static uint64_t Melange(uint64_t h, uint64_t v)
   {
      h = (h ^ v) * 0x9E3779B97F4A7C15ull;
      return h ^ (h >> 32);
   }

   static const uint8_t* Valeur(const ShaderState* s, const ShaderUniforms u) { return s->m_stateOffsets[u] < 0 ? nullptr : s->m_state.data() + s->m_stateOffsets[u]; }
   static float Reel(const ShaderState* s, const ShaderUniforms u, const int i)
   {
      const uint8_t* const p = Valeur(s, u);
      return p ? ((const float*)p)[i] : 0.f;
   }
   static const Sampler* Image(const ShaderState* s, const ShaderUniforms u)
   {
      const uint8_t* const p = Valeur(s, u);
      const int pos = p ? (*(const int*)p & 0xFF) : 0;
      return pos > 0 ? s->m_samplers[pos - 1].get() : nullptr;
   }

   // 0 = mémorisable, sinon le motif
   static int Refus(const RenderCommand* cmd)
   {
      if (cmd->m_command != RenderCommand::RC_DRAW_MESH || cmd->m_shader != cmd->m_rd->m_basicShader || !cmd->m_mb)
         return 1;
      if (cmd->m_mb->m_ib && !cmd->m_mb->m_ib->m_isStatic) // triangles modifiables
         return 7;
      const RenderState& r = cmd->m_renderState;
      if (r.GetRenderState(RenderState::ALPHABLENDENABLE) != RenderState::RS_FALSE || r.GetRenderState(RenderState::ZENABLE) != RenderState::RS_TRUE
         || r.GetRenderState(RenderState::ZWRITEENABLE) != RenderState::RS_TRUE)
         return 2;
      const ShaderState* const s = cmd->m_shaderState;
      if (Reel(s, SHADER_lightCenter_doShadow, 3) != 0.f) // ombre de la bille
         return 3;
      bool texture = false;
      for (const ShaderUniforms u : cmd->m_shader->m_uniforms[s->m_technique])
         if (ShaderUniform::coreUniforms[u].type == ShaderUniformType::SUT_Sampler)
         {
            const Sampler* const t = Image(s, u);
            if (u == SHADER_tex_base_color)
               texture = t != nullptr;
            if (u == SHADER_tex_base_transmission)
               continue; // vu plus bas
            if (t && t->m_vpinEcran && u != SHADER_tex_env && u != SHADER_tex_diffuse_env && Utilise(s, u)) // (l'ambiance est calculée une fois, au chargement)
              // image calculée pendant le jeu (reflet, réfraction)
               return 4;
         }
      // Lumière venant d'en dessous : seulement vue par un pixel non opaque
      if (Image(s, SHADER_tex_base_transmission) != nullptr && Reel(s, SHADER_fDisableLighting_top_below, 1) < 1.f)
      {
         if (Reel(s, SHADER_cBase_Alpha, 3) < 1.f)
            return 5;
         if (texture && !Image(s, SHADER_tex_base_color)->m_vpinOpaque)
            return 6;
      }
      return 0;
   }

   static bool Utilise(const ShaderState* s, const ShaderUniforms u)
   {
      if (u == SHADER_tex_reflection)
         return Reel(s, SHADER_mirrorNormal_factor, 3) > 0.f;
      if (u == SHADER_tex_refraction || u == SHADER_tex_probe_depth)
         return Reel(s, SHADER_u_basic_shade_mode, 2) != 0.f;
      return true;
   }

   // Tout ce que le shader lit, sauf la bille (ombre exclue plus haut) et la lumière du dessous (idem)
   static uint64_t Empreinte(const RenderCommand* cmd)
   {
      const ShaderState* const s = cmd->m_shaderState;
      uint64_t h = Melange((uint64_t)s->m_technique + 1, (uint64_t)(uintptr_t)cmd->m_mb->m_vb.get());
      h = Melange(h, cmd->m_mb->m_vb->m_vpinVersion.load()); // forme animée : nouvelle version à chaque mouvement
      uint32_t biais;
      memcpy(&biais, &cmd->m_renderState.m_depthBias, 4);
      h = Melange(h, biais);
      for (const ShaderUniforms u : cmd->m_shader->m_uniforms[s->m_technique])
      {
         if (u == SHADER_balls || u == SHADER_layer || u == SHADER_tex_base_transmission)
            continue;
         const uint8_t* p = Valeur(s, u);
         if (!p)
            continue;
         if (ShaderUniform::coreUniforms[u].type == ShaderUniformType::SUT_Sampler)
         {
            if (!Utilise(s, u))
               continue;
            const Sampler* const t = Image(s, u);
            h = Melange(h, (uint64_t)(uintptr_t)t);
            h = Melange(h, ((uint64_t)(t ? t->m_vpinVersion.load() : 0) << 32) | (uint32_t)(*(const int*)p >> 8));
            continue;
         }
         if ((u == SHADER_mirrorNormal_factor && !Utilise(s, SHADER_tex_reflection)) || (u == SHADER_refractionTint_thickness && !Utilise(s, SHADER_tex_refraction))
            || u == SHADER_lightCenter_doShadow)
            continue;
         int taille = ShaderUniform::coreUniforms[u].stateSize;
         for (; taille >= 8; taille -= 8, p += 8)
         {
            uint64_t v;
            memcpy(&v, p, 8);
            h = Melange(h, v);
         }
         if (taille > 0)
         {
            uint64_t v = 0;
            memcpy(&v, p, taille);
            h = Melange(h, v);
         }
      }
      return h | 1; // jamais 0
   }

   static void Journal(Calque& c, const RenderPass* pass, const unsigned int total, const unsigned int opaques, const unsigned int memorises, const bool refaire)
   {
      static const bool on = VPin::Nombre("VPIN_JOURNAL", 0) != 0;
      if (on && (c.image % 300) == 0)
      {
         PLOGI << "VPin calque [" << pass->m_name.substr(0, 40) << "] dessins " << total << ", opaques " << opaques << ", memorises " << memorises << ", refait " << c.nRefaits
               << " fois en " << c.image << " images ; refus par image : ordre " << c.refus[0] / 300 << ", type " << c.refus[1] / 300 << ", melange " << c.refus[2] / 300 << ", ombre "
               << c.refus[3] / 300 << ", ecran " << c.refus[4] / 300 << ", alpha " << c.refus[5] / 300 << ", image " << c.refus[6] / 300 << ", anime " << c.refus[7] / 300;
         memset(c.refus, 0, sizeof(c.refus));
      }
   }

   ankerl::unordered_dense::map<const RenderTarget*, std::unique_ptr<Calque>> m_calques;
   vector<Objet*> m_choix;
};
