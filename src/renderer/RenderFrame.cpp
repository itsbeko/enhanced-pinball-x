// license:GPLv3+

#include "core/stdafx.h"
#include "RenderFrame.h"
#include "RenderPass.h"
#include "RenderCommand.h"
#include "RenderDevice.h"
#include "VPinCouche.h"
#include "Epx.h"
#include "EpxVerif.h"

// Uncomment this for logging pass sorting/splitting
//#define LOG_PASS_SORTING

RenderFrame::RenderFrame(RenderDevice* renderDevice)
   : m_rd(renderDevice)
   , m_rdState(std::make_unique<RenderDeviceState>(renderDevice))
   , m_vpinCouche(std::make_unique<VPinCouche>())
   , m_epx(std::make_unique<Epx>())
   , m_epxVerif(std::make_unique<EpxVerif>())
{
}

RenderFrame::~RenderFrame()
{
   for (auto item : m_commandPool)
      delete item;
   for (auto item : m_passPool)
      delete item;
   for (auto item : m_passes)
      delete item;
}

RenderPass* RenderFrame::AddPass(const string& name, RenderTarget* const rt)
{
   RenderPass* pass;
   if (m_passPool.empty())
   {
      pass = new RenderPass(name, rt);
   }
   else
   {
      pass = m_passPool.back();
      m_passPool.pop_back();
      pass->Reset(name, rt);
   }
   m_passes.push_back(pass);
   return pass;
}

RenderCommand* RenderFrame::NewCommand()
{
   if (m_commandPool.empty())
   {
      return new RenderCommand(m_rd);
   }
   else
   {
      RenderCommand* item = m_commandPool.back();
      m_commandPool.pop_back();
      return item;
   }
}

void RenderFrame::SortPasses(RenderPass* finalPass, vector<RenderPass*>& sortedPasses)
{
   assert(std::ranges::find(sortedPasses, finalPass) == sortedPasses.end());
   sortedPasses.reserve(m_passes.size());
   vector<RenderPass*> waitingPasses; // Used passes gathered recursively from final pass, waiting to be sorted
   waitingPasses.reserve(2 * m_passes.size());
   sortedPasses.push_back(finalPass); // start with the final pass
   waitingPasses.insert(waitingPasses.begin(), finalPass->m_dependencies.begin(), finalPass->m_dependencies.end());
   while (!waitingPasses.empty())
   {
      // Select first pass not yet inserted
      RenderPass* const pass = waitingPasses.back();
      waitingPasses.pop_back();
      if (pass->m_sortKey != 0)
         continue;
      // Mark as inserted and enqueue dependencies for later insertion
      pass->m_sortKey = 1;
      waitingPasses.insert(waitingPasses.end(), pass->m_dependencies.begin(), pass->m_dependencies.end());
      // Find first consumers already placed in the sorted list
      std::vector<RenderPass*>::iterator itPass = sortedPasses.begin();
      while (FindIndexOf((*itPass)->m_dependencies, pass) == -1)
         ++itPass;
      const std::vector<RenderPass*>::iterator itPassFirstConsumer = itPass;
      // Select insertion position, moving back from first consumer while dependencies & render target constraints are still satisfied, trying to reach a pass using the same RT to optimize merging
      while (true)
      {
         if (itPass == sortedPasses.begin()) // No optimisation found: defaults to place before first consumer
         {
            itPass = itPassFirstConsumer;
            break;
         }
         --itPass;
         if (FindIndexOf(pass->m_dependencies, (*itPass)) != -1 // Invalid since we would end up before one of our dependencies: defaults to place before first consumer
            || FindIndexOf((*itPass)->m_referencedRT, pass->m_rt) != -1) // Invalid since we would overwrite the needed content of a previous pass: defaults to place before first consumer
         {
            itPass = itPassFirstConsumer;
            break;
         }
         if ((*itPass)->m_rt == pass->m_rt) // Here, would place us just after a pass on the same render target, place it after it
         {
            break;
         }
      }
      // Insert pass before the selected place, inherit constraint from follower if any
      pass->m_referencedRT.insert(pass->m_referencedRT.begin(), (*itPass)->m_referencedRT.begin(), (*itPass)->m_referencedRT.end());
      itPass = sortedPasses.insert(itPass, pass);
      // Add render target constraints from our insertion position toward all consumers (to avoid inserting a pass that would overwrite the content of the render target while it is expected by a consumer)
      std::vector<RenderPass*>::iterator itInsertionPoint = itPass, itPassLastConsumer = itPass;
      while (itInsertionPoint != sortedPasses.end())
      {
         if (FindIndexOf((*itInsertionPoint)->m_dependencies, pass) != -1)
            itPassLastConsumer = itInsertionPoint;
         ++itInsertionPoint;
      }
      while (itPass != itPassLastConsumer)
      {
         ++itPass;
         (*itPass)->m_referencedRT.push_back(pass->m_rt);
      }
   }
   // Merge consecutive passes using the same RT [Warning, dependencies are not updated (not needed) making the log after sort incorrect]
   for (std::vector<RenderPass*>::iterator itPass = sortedPasses.begin(); itPass != sortedPasses.end();)
   {
      const std::vector<RenderPass*>::iterator nextPass = itPass + 1;
      if (nextPass != sortedPasses.end() && (*nextPass)->m_mergeable && (*itPass)->m_rt == (*nextPass)->m_rt)
      {
         (*nextPass)->m_depthReadback |= (*itPass)->m_depthReadback;
         (*nextPass)->m_commands.insert((*nextPass)->m_commands.begin(), (*itPass)->m_commands.begin(), (*itPass)->m_commands.end());
         (*itPass)->m_commands.clear();
         itPass = sortedPasses.erase(itPass);
      }
      else
         ++itPass;
   }
}

bool RenderFrame::Execute(const bool log)
{
   bool rendered = false;

   if (!m_beginOfFrameCmds.empty())
   {
      rendered = true;
      for (const auto& cmd : m_beginOfFrameCmds)
         cmd();
      m_beginOfFrameCmds.clear();
   }

   if (!m_passes.empty())
   {
      // Save render/shader states
      m_rd->CopyRenderAndShaderStates(true, *m_rdState);

      // Clear last render pass to avoid cross frame references
      for (RenderPass* pass : m_passes)
         pass->m_rt->m_lastRenderPass = nullptr;

      if (log)
      {
         PLOGI << "Rendering Frame";
         std::stringstream ss1;
         ss1 << "Submitted passes: [";
         for (RenderPass* pass : m_passes)
         {
            if (pass != m_passes[0])
               ss1 << ", ";
            ss1 << '\'' << pass->m_name << '\'';
            #ifdef LOG_PASS_SORTING
            std::stringstream ss;
            ss << "> Pass '" << pass->m_name << "' [RT=" << pass->m_rt->m_name << ", " << pass->m_commands.size() << " commands, Dependencies:";
            bool first = true;
            for (RenderPass* dep : pass->m_dependencies)
            {
               if (!first)
                  ss << ", ";
               first = false;
               ss << dep->m_name;
            }
            ss << ']';
            PLOGI << ss.str();
            #endif
         }
         PLOGI << ss1.str() << ']';
      }

      // Sort passes to satisfy dependencies, avoid useless render target switching, allow merging passes for better draw call sorting/batching, drop passes that do not contribute to the final pass
      vector<RenderPass*> sortedPasses; // FIXME use list since we are populating through insertions
      RenderPass* lastPass = m_passes.back();
      for (auto pass : m_passes) // Always keep renderpasses rendering to an output window framebuffer
         if (lastPass != pass && pass->m_rt->IsBackBuffer())
            lastPass->AddPrecursor(pass);
      m_vpinCouche->DebutImage(m_passes);
      SortPasses(m_passes.back(), sortedPasses);
      // Sort commands & split on command level dependencies (commands that needs a pass to be executed just before them, used for refracting parts that uses a screen copy just before using it as a shading texture)
      for (std::vector<RenderPass*>::iterator itPass = sortedPasses.begin(); itPass != sortedPasses.end(); ++itPass)
      {
         (*itPass)->SortCommands();
         if (!m_epxImage)
            itPass = m_vpinCouche->Applique(sortedPasses, itPass, [this](const string& nom, RenderTarget* rt) { return AddPass(nom, rt); }, [this]() { return NewCommand(); });
         for (std::vector<RenderCommand*>::iterator it = (*itPass)->m_commands.begin(); it != (*itPass)->m_commands.end(); ++it)
         {
            if ((*it)->m_dependency != nullptr && (*it)->m_dependency->m_sortKey == 0)
            { // [Warning, dependencies are not updated (not needed) making the log after sort incorrect]
               // Add the pass just before the rendercommand. Warning: this only supports the refraction use scheme where we add a single pass to perform the screen copy
               (*it)->m_dependency->m_sortKey = 1;
               RenderPass* const splitPass = AddPass((*itPass)->m_name + " [Split before " + (*it)->m_dependency->m_name + ']', (*itPass)->m_rt);
               splitPass->m_epxSuite = (*itPass)->m_epxSuite;
               splitPass->m_dependencies = (*itPass)->m_dependencies;
               (*itPass)->m_epxSuite = true;
               splitPass->m_commands.insert(splitPass->m_commands.begin(), (*itPass)->m_commands.begin(), it);
               (*itPass)->m_commands.erase((*itPass)->m_commands.begin(), it);
               it = (*itPass)->m_commands.begin(); // Continue with remaining commands after split
               itPass = sortedPasses.insert(itPass, splitPass) + 1; // itPass points to the pass after the inserted pass (so the remaining part of the initial pass)
               vector<RenderPass*> subPasses;
               SortPasses((*it)->m_dependency, subPasses);
               for (RenderPass* subPass : subPasses)
                  itPass = sortedPasses.insert(itPass, subPass) + 1; // itPass points after the added dependency pass
            }
         }
      }

      if (log)
      {
         std::stringstream ss1;
         ss1 << "Sorted passes: [";
         for (RenderPass* pass : sortedPasses)
         {
            if (pass != sortedPasses[0])
               ss1 << ", ";
            ss1 << '\'' << pass->m_name << '\'';
            #ifdef LOG_PASS_SORTING
            std::stringstream ss;
            ss << "> Pass '" << pass->m_name << "' [RT=" << pass->m_rt->m_name << ", " << pass->m_commands.size() << " commands, Dependencies:";
            bool first = true;
            for (RenderPass* dep : pass->m_dependencies)
            {
               if (!first)
                  ss << ", ";
               first = false;
               ss << dep->m_name;
            }
            ss << ']';
            PLOGI << ss.str();
            #endif
         }
         PLOGI << ss1.str() << ']';
      }

      #if defined(ENABLE_DX9)
      CHECKD3D(m_rd->GetCoreDevice()->BeginScene());
      #endif

      if (m_epxImage)
      {
         // L'image d'avant d'abord : la bille la lit, dans la scene comme dans son reflet sur le plateau
         if (auto it = std::ranges::find_if(sortedPasses, [](const RenderPass* p) { return p->m_name.find("image d'avant") != string::npos; }); it != sortedPasses.end())
            std::rotate(sortedPasses.begin(), it, it + 1);
         EpxExecute(sortedPasses, log, rendered);
      }
      else
      {
         m_epx->HorsImage(sortedPasses);
         for (RenderPass* pass : sortedPasses)
            rendered |= pass->Execute(log);
      }
      m_epxImage = false;

      #if defined(ENABLE_BGFX)
      #elif defined(ENABLE_OPENGL)
      if (rendered)
         glFlush(); // Push command queue to the GPU without blocking (tells the GPU that the render queue is ready to be executed)
      #elif defined(ENABLE_DX9)
      CHECKD3D(m_rd->GetCoreDevice()->EndScene());
      #endif

      // Recycle commands & passes
      for (RenderPass* pass : m_passes)
         pass->RecycleCommands(m_commandPool);
      m_passPool.insert(m_passPool.end(), m_passes.begin(), m_passes.end());
      m_passes.clear();

      // Restore render/shader states
      m_rd->CopyRenderAndShaderStates(false, *m_rdState);
   }

   if (!m_endOfFrameCmds.empty())
   {
      rendered = true;
      for (const auto& cmd : m_endOfFrameCmds)
         cmd();
      m_endOfFrameCmds.clear();
   }

   return rendered;
}

void RenderFrame::EpxExecute(const vector<RenderPass*>& passes, const bool log, bool& rendered)
{
   if (m_epxVerif->Fige(m_rd, m_epxFinale, false))
      return;
   m_epx->Analyse(passes);
   static const char* const quelle = getenv("EPX_DIFF_IMAGE"); // image interne a comparer plutot que l'image finie
   if (quelle)
      for (const RenderPass* const p : passes)
         if (p->m_rt->m_name == quelle)
         {
            m_epxFinale = p->m_rt;
            break;
         }
   m_epxVerif->Avant(m_rd, m_epxFinale);
   EpxPrepa::Avance([](const std::string& n, const uint32_t o) { EpxMatiere::Prepare(n, o); });
   EpxMatiere::s_permis = true;
   if (EpxNoire::Actif()) EpxNoire::Ici().Nom("Photo du decor");
   m_epx->Photographie(passes);
   Epx::s_actif = true;
   if (Epx::PlateauAComparer(passes))
   {
      for (RenderPass* const p : passes)
         m_epx->Refaire(p, rendered);
      Epx::LaPreuve().rt = nullptr;
      m_epx->HorsImage(passes); // rien d'autre n'a ete dessine : tout sera refait a l'image suivante
      Epx::s_actif = false;
      return;
   }
   for (size_t i = 0; i < passes.size(); i++)
   {
      const Epx::Mode mode = m_epx->ModeDe(i);
      EpxMatiere::s_permis = !passes[i]->m_name.starts_with("PreRender");
      if (EpxNoire::Actif()) EpxNoire::Ici().Nom(passes[i]->m_name + " -> " + passes[i]->m_rt->m_name);
      m_epx->Colle(passes[i], i, false);
      if (mode == Epx::M_SAUTE)
      {
         m_epx->Refaire(passes[i], rendered);
         m_epx->Colle(passes[i], i, true);
         continue;
      }
      if (passes[i]->m_rt->IsBackBuffer() && m_epx->VersEcran(passes[i], rendered))
         continue;
      Epx::s_rects = mode == Epx::M_ZONES ? m_epx->RectsDe(passes[i]->m_rt) : nullptr;
      rendered |= passes[i]->Execute(log);
      Epx::s_rects = nullptr;
      m_epx->Colle(passes[i], i, true);
   }
   Epx::s_actif = false;
   EpxMatiere::s_permis = false;
   m_epxVerif->Image(*m_epx, m_rd, passes, m_epxFinale);
   m_epxVerif->Fige(m_rd, m_epxFinale, true);
}

void RenderFrame::Discard()
{
   m_epxImage = false;
   // Recycle commands & passes
   for (RenderPass* pass : m_passes)
   {
      pass->RecycleCommands(m_commandPool);
      pass->m_rt->m_lastRenderPass = nullptr;
   }
   m_passPool.insert(m_passPool.end(), m_passes.begin(), m_passes.end());
   m_passes.clear();
   m_endOfFrameCmds.clear();
}
