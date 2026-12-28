# pose_bgfx.py <dossier bgfx.cmake d'EPX> : recopies groupées, et mise à jour partielle des fenêtres (Vulkan)
import sys, os, shutil
p = os.path.join(sys.argv[1], 'bgfx/src/renderer_vk.cpp')
if not os.path.exists(p + '.orig'): shutil.copy(p, p + '.orig')
t = open(p + '.orig', encoding='utf-8').read()
def r(a, b):
    global t
    assert t.count(a) == 1, (t.count(a), a)
    t = t.replace(a, b)
# 0. Lampes et flashs : melange a deux sorties du shader (le facteur constant, jamais utilise par VPX, devient la deuxieme sortie)
for avant, apres in ((".dualSrcBlend                            = VK_FALSE,", ".dualSrcBlend                            = supportedFeatures.dualSrcBlend,"),
                     ("{ VK_BLEND_FACTOR_CONSTANT_COLOR,           VK_BLEND_FACTOR_CONSTANT_COLOR           }, // FACTOR", "{ VK_BLEND_FACTOR_SRC1_COLOR,               VK_BLEND_FACTOR_SRC1_ALPHA               }, // FACTOR (VPin)")):
    if apres not in t: r(avant, apres)
# 1. Copies de suite entre les mêmes images : un seul ordre, une seule barrière
r("""		bs0 = _bs;

		while (bs0.hasItem(_view) )
		{
			const BlitItem& blit = bs0.advance();
""", """		bs0 = _bs;

		static VkImageCopy epxCopies[BGFX_CONFIG_MAX_BLIT_ITEMS];
		uint32_t epxNum = 0;

		while (bs0.hasItem(_view) )
		{
			const BlitItem& blit = bs0.advance();
			const BlitItem* epxNext = NULL;
			BlitState epxPeek = bs0;
			if (epxPeek.hasItem(_view) )
			{
				epxNext = &epxPeek.advance();
			}
""")
r("""			vkCmdCopyImage(
				  m_commandBuffer
				, VK_NULL_HANDLE != src.m_singleMsaaImage ? src.m_singleMsaaImage : src.m_textureImage
				, VK_NULL_HANDLE != src.m_singleMsaaImage ? src.m_currentSingleMsaaImageLayout : src.m_currentImageLayout
				, dst.m_textureImage
				, dst.m_currentImageLayout
				, 1
				, &copyInfo
				);
""", """			epxCopies[epxNum++] = copyInfo;

			if (NULL != epxNext
			&&  epxNext->m_src.idx == blit.m_src.idx
			&&  epxNext->m_dst.idx == blit.m_dst.idx
			&&  blit.m_src.idx != blit.m_dst.idx)
			{
				continue;
			}

			vkCmdCopyImage(
				  m_commandBuffer
				, VK_NULL_HANDLE != src.m_singleMsaaImage ? src.m_singleMsaaImage : src.m_textureImage
				, VK_NULL_HANDLE != src.m_singleMsaaImage ? src.m_currentSingleMsaaImageLayout : src.m_currentImageLayout
				, dst.m_textureImage
				, dst.m_currentImageLayout
				, epxNum
				, epxCopies
				);
			epxNum = 0;

			if (NULL != epxNext
			&&  epxNext->m_dst.idx != blit.m_dst.idx
			&&  epxNext->m_src.idx != blit.m_dst.idx)
			{
				continue; // l'image suivante est une autre : pas d'attente entre les deux
			}
""")
# 2. Âge de l'image rendue par la fenêtre
r("		layout = toPresent ? layout : VK_IMAGE_LAYOUT_UNDEFINED;\n", """		if (!toPresent)
		{
			// EPX : depuis combien d'images présentées celle-ci n'a pas été touchée (0 : contenu inconnu)
			const uint64_t vu = m_epxVu[m_backBufferColorIdx];
			g_epxAge = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR == layout && 0 != vu ? uint32_t(m_epxSerie + 1 - vu) : 0;
			m_epxVu[m_backBufferColorIdx] = ++m_epxSerie;
			m_epxAge = g_epxAge;
		}
		layout = toPresent ? layout : (0 != m_epxAge ? layout : VK_IMAGE_LAYOUT_UNDEFINED);
""")
r("		m_needPresent = m_swapChain.m_needPresent;\n		m_currentFramebuffer =", "		m_needPresent = m_swapChain.m_needPresent;\n		g_epxAge = m_swapChain.m_epxAge;\n		m_currentFramebuffer =")
r("		m_backBufferColorIdx = 0;\n", "		m_backBufferColorIdx = 0;\n		bx::memSet(m_epxVu, 0, sizeof(m_epxVu) );\n")
i = t.index('#include "bgfx_p.h"')
t = t[:i] + '#include "bgfx_p.h"\n#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <atomic>\n#include <vector>\n#include <bx/hash.h>\n#if defined(_WIN32)\n#define EPX_EXPORT __declspec(dllexport)\n#else\n#define EPX_EXPORT __attribute__((visibility("default")))\n#endif\n' + t[i + len('#include "bgfx_p.h"'):]
r("""				const RenderDraw& draw = renderItem.draw;

				rendererUpdateUniforms(""", """				const RenderDraw& draw = renderItem.draw;

				if (const uint8_t epxAge = view < 1024 ? epx_ageVue[view] : 0; 0 != epxAge && epxAge != (g_epxAge >= 1 && g_epxAge <= 4 ? g_epxAge : 7) )
				{
					continue;
				}

				rendererUpdateUniforms(""")
# Une vue sautee ne vide pas non plus la fenetre
r("							if (BGFX_CLEAR_NONE != clr.m_flags)\n", """							const uint8_t epxAgeVue = view < 1024 ? epx_ageVue[view] : 0;
							if (BGFX_CLEAR_NONE != clr.m_flags
							&& (0 == epxAgeVue || epxAgeVue == (g_epxAge >= 1 && g_epxAge <= 4 ? g_epxAge : 7) ) )
""")
j = t.index("namespace bgfx { namespace vk\n{\n")
t = t[:j] + """// EPX : vues à ne dessiner que si l'image de la fenêtre a l'âge voulu (1 à 4 ; 7 : tout autre cas ; 0 : toujours)
static uint8_t epx_ageVue[1024] = {};
#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default")))
#endif
void epx_age(uint16_t _view, uint8_t _age) { if (_view < 1024) epx_ageVue[_view] = _age; }
static uint32_t g_epxAge = 0;
// EPX : duree de chaque vue, rendue avec le numero de SON image (les ViewStats melangent deux images). Lu par le meme fil
struct EpxTemps { uint32_t image, vue; uint64_t debut, fin; };
static EpxTemps epx_anneau[16384];
static uint32_t epx_ecrits = 0;
#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default")))
#endif
uint32_t epx_temps(uint32_t _depuis, EpxTemps* _sortie, uint32_t _place)
{
	uint32_t n = 0;
	for (; n < _place && _depuis + n < epx_ecrits; ++n) _sortie[n] = epx_anneau[(_depuis + n) % 16384];
	return n;
}

""" + t[j:]
r("			result.m_end    = m_queryResult[offset+1];\n\n			return true;", "			result.m_end    = m_queryResult[offset+1];\n			epx_anneau[epx_ecrits++ % 16384] = { query.m_frameNum, query.m_resultIdx, result.m_begin, result.m_end };\n\n			return true;")
# Dessins préparés au chargement (EpxPrepa.h) : chaque dessin neuf est retenu, puis refait sous l'écran de démarrage au lancement suivant
j = t.index("		VkPipeline getPipeline(uint64_t _state, uint32_t _rgba, uint64_t _stencil")
i = t.index("			uint32_t length = g_callback->cacheReadSize(hash);", j)
k = t.index("			return pipeline;\n		}\n", i)
t = t[:i] + """			const int64_t epxDebut = bx::getHPCounter();
			VK_CHECK(vkCreateGraphicsPipelines(
				  m_device
				, m_pipelineCache
				, 1
				, &graphicsPipeline
				, m_allocatorCb
				, &pipeline
				) );
			m_pipelineStateCache.add(hash, pipeline);
			s_epxPrepa.note(hash, _state, _rgba, _stencil, _numStreams, _layouts, program, frameBuffer.m_renderPassHashKey, _numInstanceData, double(bx::getHPCounter() - epxDebut) * 1000.0 / double(bx::getHPFrequency() ) );

""" + t[k:]
t = t[:j] + """		void epxPrepare()
		{
			EpxPreparation& e = s_epxPrepa;
			const int phase = e.phase.load();
			if (0 == phase)
			{
				if (e.garder)
				{
					e.garder = false;
					e.garde(m_device, m_pipelineCache);
				}
				return;
			}
			e.lit();
			const int64_t debut = bx::getHPCounter();
			const FrameBufferHandle avant = m_fbh;
			uint32_t reste = 0;
			for (EpxDessin& d : e.dessins)
			{
				if (d.fait)
				{
					continue;
				}
				++reste;
				if (bx::getHPCounter() - debut > bx::getHPFrequency() / 8)
				{
					continue; // le reste a l'image suivante : la barre avance
				}
				uint16_t prog = kInvalidHandle;
				for (uint32_t ii = 0; ii < BX_COUNTOF(m_program) && kInvalidHandle == prog; ++ii)
				{
					const ProgramVK& p = m_program[ii];
					if (NULL != p.m_vsh && p.m_vsh->m_hash == d.vsh && (NULL == p.m_fsh ? 0 : p.m_fsh->m_hash) == d.fsh)
					{
						prog = uint16_t(ii);
					}
				}
				if (kInvalidHandle == prog)
				{
					continue;
				}
				FrameBufferHandle fbh = BGFX_INVALID_HANDLE;
				bool trouve = m_backBuffer.m_renderPassHashKey == d.passe;
				for (uint32_t ii = 0; ii < BX_COUNTOF(m_frameBuffers) && !trouve; ++ii)
				{
					const FrameBufferVK& f = m_frameBuffers[ii];
					if (VK_NULL_HANDLE != f.m_renderPass && f.m_renderPassHashKey == d.passe)
					{
						fbh.idx = uint16_t(ii);
						trouve = true;
					}
				}
				if (!trouve)
				{
					continue;
				}
				const VertexLayout* formes[2] = { &d.formes[0], &d.formes[1] };
				m_fbh = fbh;
				ProgramHandle ph = { prog };
				getPipeline(d.etat, d.rgba, d.pochoir, d.flux, formes, ph, d.instances);
				d.fait = true;
				--reste;
				++e.faits;
			}
			m_fbh = avant;
			e.reste = reste;
			++e.tours;
		}

""" + t[j:]
r("				pcci.initialDataSize = 0;\n				pcci.pInitialData    = NULL;\n				result = vkCreatePipelineCache", "				uint32_t epxTaille = 0;\n				void* const epxDonnees = s_epxPrepa.reprend(epxTaille);\n				pcci.initialDataSize = epxTaille;\n				pcci.pInitialData    = epxDonnees;\n				result = vkCreatePipelineCache")
r("&m_pipelineCache);\n\n				if (VK_SUCCESS != result)", "&m_pipelineCache);\n				free(epxDonnees);\n\n				if (VK_SUCCESS != result)")
r("		if (updateResolution(_render->m_resolution) )\n		{\n			return;\n		}\n", "		if (updateResolution(_render->m_resolution) )\n		{\n			return;\n		}\n\n		epxPrepare();\n")
# les outils, juste avant le contexte
a = "	struct RendererContextVK : public RendererContextI\n"
r(a, """	struct EpxDessin
	{
		uint32_t cle, vsh, fsh, passe, rgba;
		uint8_t flux, instances, fait, vide;
		uint64_t etat, pochoir;
		VertexLayout formes[2];
	};
	struct EpxPreparation
	{
		FILE* (*ouvre)(const char*, const char*) = NULL;
		std::atomic<int> phase { 0 };
		std::atomic<uint32_t> reste { 0 }, faits { 0 }, tours { 0 };
		std::vector<EpxDessin> dessins;
		bool lu = false, garder = false, neuf = false;
		static constexpr uint32_t kMarque = 0x31445045u + uint32_t(sizeof(EpxDessin) ) * 65536u;

		void lit()
		{
			if (lu || NULL == ouvre)
			{
				return;
			}
			lu = true;
			for (const char* mode : { "L", "rb" })
			{
				FILE* f = ouvre("epx-dessins.bin", mode);
				uint32_t m = 0;
				if (NULL != f && 1 == fread(&m, 4, 1, f) && m == kMarque)
				{
					for (EpxDessin d; dessins.size() < 4096 && 1 == fread(&d, sizeof(d), 1, f);)
					{
						d.fait = 0;
						if (d.flux <= 2 && !connu(d.cle) )
						{
							dessins.push_back(d);
						}
					}
				}
				if (NULL != f)
				{
					fclose(f);
				}
			}
		}
		bool connu(uint32_t _cle)
		{
			for (EpxDessin& d : dessins)
			{
				if (d.cle == _cle)
				{
					return true;
				}
			}
			return false;
		}
		void note(uint32_t _cle, uint64_t _etat, uint32_t _rgba, uint64_t _pochoir, uint8_t _flux, const VertexLayout** _formes, const ProgramVK& _p, uint32_t _passe, uint8_t _instances, double _ms)
		{
			static const bool dit = NULL != getenv("EPX_PIPE");
			neuf = true;
			if (dit)
			{
				fprintf(stderr, "EPX dessin %08x en %.1f ms, image %u, %s\\n", _cle, _ms, epx_ecrits, 0 != phase.load() ? "prepare" : "EN JEU");
			}
			if (NULL == ouvre || _flux > 2)
			{
				return;
			}
			lit();
			for (EpxDessin& d : dessins)
			{
				if (d.cle == _cle)
				{
					d.fait = 1;
					return;
				}
			}
			EpxDessin d;
			memset( (void*)&d, 0, sizeof(d) );
			d.cle = _cle; d.vsh = _p.m_vsh->m_hash; d.fsh = NULL == _p.m_fsh ? 0 : _p.m_fsh->m_hash; d.passe = _passe; d.rgba = _rgba;
			d.flux = _flux; d.instances = _instances; d.etat = _etat; d.pochoir = _pochoir;
			for (uint32_t ii = 0; ii < _flux; ++ii)
			{
				d.formes[ii] = *_formes[ii];
			}
			FILE* f = ouvre("epx-dessins.bin", "ab");
			if (NULL != f)
			{
				fseek(f, 0, SEEK_END);
				if (0 == ftell(f) )
				{
					const uint32_t m = kMarque;
					fwrite(&m, 4, 1, f);
				}
				fwrite(&d, sizeof(d), 1, f);
				fclose(f);
			}
			d.fait = 1;
			dessins.push_back(d);
		}
		// Resultat du pilote : taille et somme de controle devant, un fichier abime est ignore
		void* reprend(uint32_t& _taille)
		{
			FILE* f = NULL == ouvre ? NULL : ouvre("epx-pilote.bin", "rb");
			uint32_t t[2] = {};
			void* p = NULL;
			if (NULL != f && 1 == fread(t, 8, 1, f) && 0 < t[0] && t[0] < (256u<<20) )
			{
				p = malloc(t[0]);
				if (1 != fread(p, t[0], 1, f) || bx::hash<bx::HashMurmur2A>(p, t[0]) != t[1])
				{
					free(p);
					p = NULL;
				}
			}
			if (NULL != f)
			{
				fclose(f);
			}
			_taille = NULL == p ? 0 : t[0];
			return p;
		}
		void garde(VkDevice _device, VkPipelineCache _cache)
		{
			size_t n = 0;
			if (!neuf || NULL == ouvre || VK_SUCCESS != vkGetPipelineCacheData(_device, _cache, &n, NULL) || 0 == n)
			{
				return;
			}
			neuf = false;
			void* p = malloc(n);
			if (VK_SUCCESS == vkGetPipelineCacheData(_device, _cache, &n, p) )
			{
				const uint32_t t[2] = { uint32_t(n), bx::hash<bx::HashMurmur2A>(p, uint32_t(n) ) };
				FILE* f = ouvre("epx-pilote.bin", "wb");
				if (NULL != f)
				{
					fwrite(t, 8, 1, f);
					fwrite(p, n, 1, f);
					fclose(f);
				}
			}
			free(p);
		}
	};
	static EpxPreparation s_epxPrepa;

""" + a)
t += """
extern "C" EPX_EXPORT void epx_dessins(FILE* (*_ouvre)(const char*, const char*) ) { bgfx::vk::s_epxPrepa.ouvre = _ouvre; }
extern "C" EPX_EXPORT void epx_prepare(int _phase)
{
	if (0 == _phase) { bgfx::vk::s_epxPrepa.garder = true; }
	bgfx::vk::s_epxPrepa.phase = _phase;
}
extern "C" EPX_EXPORT uint32_t epx_reste(uint32_t* _faits)
{
	*_faits = bgfx::vk::s_epxPrepa.faits;
	return bgfx::vk::s_epxPrepa.reste | (bgfx::vk::s_epxPrepa.tours << 16);
}
"""
# 3. Le temps des recopies compte dans celui de leur passe
a = t.index("					if (beginRenderPass && bs.hasItem(view) )\n"); b = t.index("					profiler.begin(view);\n", a)
t = t[:a] + "					profiler.begin(view);\n" + t[a:b] + t[b + len("					profiler.begin(view);\n"):]
open(p, 'w', encoding='utf-8').write(t)
h = os.path.join(sys.argv[1], 'bgfx/src/renderer_vk.h')
if not os.path.exists(h + '.orig'): shutil.copy(h, h + '.orig')
t = open(h + '.orig', encoding='utf-8').read()
r("		uint32_t       m_backBufferColorIdx;\n", "		uint32_t       m_backBufferColorIdx;\n		uint64_t m_epxVu[kMaxBackBuffers] = {};\n		uint64_t m_epxSerie = 0;\n		uint32_t m_epxAge = 0;\n")
open(h, 'w', encoding='utf-8').write(t)
