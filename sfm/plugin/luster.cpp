#include "BaseVSShader.h"
#include "cpp_shader_constant_register_map.h"
#include "renderparm.h"

// Same order as in build.py
enum { PASS_AMBIENT, PASS_LAMP, PASS_NORMAL };
const int VS_COMBOS = 4, PS_COMBOS = 20;

BEGIN_VS_SHADER(Luster, "Metal and roughness with the layers of OpenPBR")
	BEGIN_SHADER_PARAMS
		SHADER_PARAM(BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "only for materials shared with Garry's Mod")
		SHADER_PARAM(ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "env_cubemap", "what it reflects")
		SHADER_PARAM(ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(LUSTER, SHADER_PARAM_TYPE_TEXTURE, "", "normal map, height in alpha. 1 goes by the textures the material already has")
		SHADER_PARAM(COMPRESS, SHADER_PARAM_TYPE_TEXTURE, "", "base colour where a face is squeezed")
		SHADER_PARAM(STRETCH, SHADER_PARAM_TYPE_TEXTURE, "", "base colour where a face is stretched")
		SHADER_PARAM(BUMPCOMPRESS, SHADER_PARAM_TYPE_TEXTURE, "", "normal map where a face is squeezed")
		SHADER_PARAM(BUMPSTRETCH, SHADER_PARAM_TYPE_TEXTURE, "", "normal map where a face is stretched")
		SHADER_PARAM(LUSTERARM, SHADER_PARAM_TYPE_TEXTURE, "", "occlusion, roughness, metal, height")
		SHADER_PARAM(MRAOTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "in place of $lusterarm, as the PBR shader has it: metal, roughness, occlusion. Height is in the normal map")
		SHADER_PARAM(METALNESSFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "times the metal of $mraotexture")
		SHADER_PARAM(AOFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "times the occlusion of $mraotexture")
		SHADER_PARAM(LUSTERROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "1", "times the alpha of $basetexture, without $lusterarm")
		SHADER_PARAM(LUSTERMETAL, SHADER_PARAM_TYPE_FLOAT, "0", "without $lusterarm")
		SHADER_PARAM(LUSTERDEPTH, SHADER_PARAM_TYPE_FLOAT, "0", "depth of the parallax in units")
		SHADER_PARAM(LUSTERGLOW, SHADER_PARAM_TYPE_TEXTURE, "", "emissive map")
		SHADER_PARAM(LUSTERGLOWSCALE, SHADER_PARAM_TYPE_FLOAT, "1", "")
		SHADER_PARAM(LUSTERGLOWTINT, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(LUSTERGLOWBASE, SHADER_PARAM_TYPE_BOOL, "0", "times the colour of $basetexture")
		SHADER_PARAM(LUSTERLAYERS, SHADER_PARAM_TYPE_TEXTURE, "", "coat, fuzz, subsurface or transmission, film thickness")
		SHADER_PARAM(LUSTERANGLE, SHADER_PARAM_TYPE_FLOAT, "0", "which way it is brushed, in degrees")
		SHADER_PARAM(LUSTERFLAKES, SHADER_PARAM_TYPE_FLOAT, "0", "metal flakes in paint")
		SHADER_PARAM(LUSTERTHICKNESS, SHADER_PARAM_TYPE_FLOAT, "4", "thickness of glass in units")
		SHADER_PARAM(LUSTERREFLECT, SHADER_PARAM_TYPE_FLOAT, "1", "strength of what the cubemap shows")
		SHADER_PARAM(LUSTERAMBIENT, SHADER_PARAM_TYPE_FLOAT, "0", "how much the cubemap also lights it")
		SHADER_PARAM(LUSTERTURN, SHADER_PARAM_TYPE_FLOAT, "0", "how the cubemap is turned, in degrees")
		SHADER_PARAM(LUSTERGEM, SHADER_PARAM_TYPE_FLOAT, "0", "how much its back sends the light round inside, like a cut stone")
		SHADER_PARAM(LUSTERCONTACT, SHADER_PARAM_TYPE_FLOAT, "1", "how much of the scene's ambient occlusion to use")
		SHADER_PARAM(LUSTERROUGHEN, SHADER_PARAM_TYPE_FLOAT, "1", "times the roughness, wherever it comes from")
		SHADER_PARAM(LUSTERPLAIN, SHADER_PARAM_TYPE_BOOL, "0", "the alpha of $basetexture is not roughness")
		SHADER_PARAM(LUSTERLAYERED, SHADER_PARAM_TYPE_BOOL, "0", "keeps coat, fuzz and the others ready for SFM's override materials")
		SHADER_PARAM(SPECULAR_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "1", "")
		SHADER_PARAM(SPECULAR_COLOR, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(SPECULAR_IOR, SHADER_PARAM_TYPE_FLOAT, "1.5", "")
		SHADER_PARAM(SPECULAR_ROUGHNESS_ANISOTROPY, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(COAT_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(COAT_COLOR, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(COAT_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(COAT_IOR, SHADER_PARAM_TYPE_FLOAT, "1.6", "")
		SHADER_PARAM(COAT_DARKENING, SHADER_PARAM_TYPE_FLOAT, "1", "")
		SHADER_PARAM(FUZZ_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(FUZZ_COLOR, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(FUZZ_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "0.5", "")
		SHADER_PARAM(SUBSURFACE_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(SUBSURFACE_COLOR, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(TRANSMISSION_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(TRANSMISSION_COLOR, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "")
		SHADER_PARAM(THIN_FILM_WEIGHT, SHADER_PARAM_TYPE_FLOAT, "0", "")
		SHADER_PARAM(THIN_FILM_THICKNESS, SHADER_PARAM_TYPE_FLOAT, "0.5", "in micrometres")
		SHADER_PARAM(THIN_FILM_IOR, SHADER_PARAM_TYPE_FLOAT, "1.4", "")
		SHADER_PARAM(INFRONT, SHADER_PARAM_TYPE_TEXTURE, "", "")
	END_SHADER_PARAMS

	float Number(IMaterialVar **params, int i) { return params[i]->GetFloatValue(); }
	bool Layered(IMaterialVar **params)
	{
		return params[LUSTERLAYERED]->GetIntValue() || Number(params, COAT_WEIGHT) > 0 || Number(params, FUZZ_WEIGHT) > 0 || Number(params, SUBSURFACE_WEIGHT) > 0 || Number(params, TRANSMISSION_WEIGHT) > 0
			|| Number(params, THIN_FILM_WEIGHT) > 0 || Number(params, SPECULAR_ROUGHNESS_ANISOTROPY) > 0 || Number(params, LUSTERFLAKES) > 0;
	}

	bool Wrinkled(IMaterialVar **params)
	{
		return IS_FLAG_SET(MATERIAL_VAR_MODEL) && !IS_FLAG_SET(MATERIAL_VAR_TRANSLUCENT)
			&& (params[COMPRESS]->IsDefined() || params[STRETCH]->IsDefined() || params[BUMPCOMPRESS]->IsDefined() || params[BUMPSTRETCH]->IsDefined());
	}

	SHADER_INIT_PARAMS()
	{
		if (params[LUSTER]->IsDefined() && !strcmp(params[LUSTER]->GetStringValue(), "1"))
		{
			InitIntParam(LUSTERPLAIN, params, 1);
			InitFloatParam(LUSTERROUGHNESS, params, 0.6f);
			if (params[BUMPMAP]->IsDefined())
				params[LUSTER]->SetStringValue(params[BUMPMAP]->GetStringValue());
			else
				params[LUSTER]->SetUndefined();
		}
		if (Wrinkled(params))
		{
			const int from[] = { BASETEXTURE, BASETEXTURE, LUSTER, LUSTER }, to[] = { COMPRESS, STRETCH, BUMPCOMPRESS, BUMPSTRETCH };
			for (int i = 0; i < ARRAYSIZE(to); i++)
				if (!params[to[i]]->IsDefined() && params[from[i]]->IsDefined())
					params[to[i]]->SetStringValue(params[from[i]]->GetStringValue());
		}
		InitFloatParam(LUSTERROUGHNESS, params, 1);
		InitFloatParam(METALNESSFACTOR, params, 1);
		InitFloatParam(AOFACTOR, params, 1);
		InitFloatParam(LUSTERGLOWSCALE, params, 1);
		InitVecParam(LUSTERGLOWTINT, params, 1, 1, 1);
		InitFloatParam(LUSTERTHICKNESS, params, 4);
		InitFloatParam(LUSTERREFLECT, params, 1);
		InitFloatParam(LUSTERCONTACT, params, 1);
		InitFloatParam(LUSTERROUGHEN, params, 1);
		InitIntParam(LUSTERPLAIN, params, 0);
		InitIntParam(LUSTERLAYERED, params, 0);
		InitFloatParam(SPECULAR_WEIGHT, params, 1);
		InitVecParam(SPECULAR_COLOR, params, 1, 1, 1);
		InitFloatParam(SPECULAR_IOR, params, 1.5f);
		InitVecParam(COAT_COLOR, params, 1, 1, 1);
		InitFloatParam(COAT_IOR, params, 1.6f);
		InitFloatParam(COAT_DARKENING, params, 1);
		InitVecParam(FUZZ_COLOR, params, 1, 1, 1);
		InitFloatParam(FUZZ_ROUGHNESS, params, 0.5f);
		InitVecParam(SUBSURFACE_COLOR, params, 1, 1, 1);
		InitVecParam(TRANSMISSION_COLOR, params, 1, 1, 1);
		InitFloatParam(THIN_FILM_THICKNESS, params, 0.5f);
		InitFloatParam(THIN_FILM_IOR, params, 1.4f);
		const int zero[] = { ALPHATESTREFERENCE, LUSTERMETAL, LUSTERDEPTH, LUSTERANGLE, LUSTERFLAKES, LUSTERAMBIENT, LUSTERTURN, LUSTERGEM, SPECULAR_ROUGHNESS_ANISOTROPY, COAT_WEIGHT, COAT_ROUGHNESS, FUZZ_WEIGHT, SUBSURFACE_WEIGHT, TRANSMISSION_WEIGHT, THIN_FILM_WEIGHT };
		for (int i = 0; i < ARRAYSIZE(zero); i++)
			InitFloatParam(zero[i], params, 0);
		if (!params[ENVMAP]->IsDefined())
			params[ENVMAP]->SetStringValue("env_cubemap");
		params[FLASHLIGHTTEXTURE]->SetStringValue("effects/flashlight_border");
		params[INFRONT]->SetStringValue("_rt_IFM_Front_ND_Buffer");

		SET_FLAGS2(MATERIAL_VAR2_SUPPORTS_FLASHLIGHT);
		SET_FLAGS2(MATERIAL_VAR2_USE_FLASHLIGHT);
		SET_FLAGS2(MATERIAL_VAR2_USE_GBUFFER0);
		SET_FLAGS2(MATERIAL_VAR2_USE_GBUFFER1);
		if (IS_FLAG_SET(MATERIAL_VAR_MODEL))
		{
			SET_FLAGS2(MATERIAL_VAR2_SUPPORTS_HW_SKINNING);
			SET_FLAGS2(MATERIAL_VAR2_LIGHTING_VERTEX_LIT);
			SET_FLAGS2(MATERIAL_VAR2_DIFFUSE_BUMPMAPPED_MODEL);
			SET_FLAGS2(MATERIAL_VAR2_NEEDS_TANGENT_SPACES);
			SET_FLAGS2(MATERIAL_VAR2_NEEDS_BAKED_LIGHTING_SNAPSHOTS);
		}
		else
		{
			SET_FLAGS2(MATERIAL_VAR2_LIGHTING_LIGHTMAP);
			SET_FLAGS2(MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP);
		}
		if (IS_FLAG_SET(MATERIAL_VAR_TRANSLUCENT) && Number(params, TRANSMISSION_WEIGHT) > 0)
			SET_FLAGS2(MATERIAL_VAR2_NEEDS_FULL_FRAME_BUFFER_TEXTURE);
	}

	SHADER_FALLBACK { return 0; }

	SHADER_INIT
	{
		LoadTexture(FLASHLIGHTTEXTURE, TEXTUREFLAGS_SRGB);
		LoadTexture(INFRONT);
		if (params[BASETEXTURE]->IsDefined()) LoadTexture(BASETEXTURE, TEXTUREFLAGS_SRGB);
		if (params[LUSTER]->IsDefined()) LoadBumpMap(LUSTER);
		if (params[LUSTERARM]->IsDefined()) LoadTexture(LUSTERARM);
		if (params[MRAOTEXTURE]->IsDefined()) LoadTexture(MRAOTEXTURE);
		if (params[LUSTERGLOW]->IsDefined()) LoadTexture(LUSTERGLOW, TEXTUREFLAGS_SRGB);
		if (params[LUSTERLAYERS]->IsDefined()) LoadTexture(LUSTERLAYERS);
		if (Wrinkled(params))
		{
			if (params[COMPRESS]->IsDefined()) LoadTexture(COMPRESS, TEXTUREFLAGS_SRGB);
			if (params[STRETCH]->IsDefined()) LoadTexture(STRETCH, TEXTUREFLAGS_SRGB);
			if (params[BUMPCOMPRESS]->IsDefined()) LoadBumpMap(BUMPCOMPRESS);
			if (params[BUMPSTRETCH]->IsDefined()) LoadBumpMap(BUMPSTRETCH);
		}
		LoadCubeMap(ENVMAP, TEXTUREFLAGS_ALL_MIPS | (g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE ? TEXTUREFLAGS_SRGB : 0));
	}

	SHADER_DRAW
	{
		bool lamp = UsingFlashlight(params), brush = !IS_FLAG_SET(MATERIAL_VAR_MODEL), glass = IS_FLAG_SET(MATERIAL_VAR_TRANSLUCENT) != 0, wrinkles = Wrinkled(params);

		SHADOW_STATE
		{
			bool normals = IS_FLAG2_SET(MATERIAL_VAR2_USE_GBUFFER0) && IS_FLAG2_SET(MATERIAL_VAR2_USE_GBUFFER1);
			int pass = normals ? PASS_NORMAL : lamp ? PASS_LAMP : PASS_AMBIENT;
			int filter = pass == PASS_LAMP ? g_pHardwareConfig->GetShadowFilterMode() : 0;
			bool layers = pass != PASS_NORMAL && Layered(params);

			SetInitialShadowState();
			static const Sampler_t used[] = { SHADER_SAMPLER0, SHADER_SAMPLER1, SHADER_SAMPLER2, SHADER_SAMPLER3, SHADER_SAMPLER7, SHADER_SAMPLER10, SHADER_SAMPLER11, SHADER_SAMPLER12, SHADER_SAMPLER13 };
			for (int i = 0; i < ARRAYSIZE(used); i++)
				pShaderShadow->EnableTexture(used[i], true);
			pShaderShadow->EnableSRGBRead(SHADER_SAMPLER0, true);
			pShaderShadow->EnableSRGBRead(SHADER_SAMPLER2, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE);
			pShaderShadow->EnableSRGBRead(SHADER_SAMPLER3, true);
			pShaderShadow->EnableSRGBRead(SHADER_SAMPLER12, true);
			pShaderShadow->EnableSRGBRead(SHADER_SAMPLER13, true);
			if (wrinkles)
			{
				static const Sampler_t more[] = { SHADER_SAMPLER8, SHADER_SAMPLER9, SHADER_SAMPLER14 };
				for (int i = 0; i < ARRAYSIZE(more); i++)
					pShaderShadow->EnableTexture(more[i], true);
				pShaderShadow->EnableSRGBRead(SHADER_SAMPLER8, true);
				pShaderShadow->EnableSRGBRead(SHADER_SAMPLER9, true);
			}
			else
				pShaderShadow->EnableTexture(SHADER_SAMPLER8, true);
			if (IS_FLAG_SET(MATERIAL_VAR_NOCULL))
				pShaderShadow->EnableCulling(false);
			if (lamp)
			{
				pShaderShadow->EnableBlending(true);
				pShaderShadow->BlendFunc(SHADER_BLEND_ONE, SHADER_BLEND_ONE);
				pShaderShadow->EnableTexture(SHADER_SAMPLER4, true);
				pShaderShadow->SetShadowDepthFiltering(SHADER_SAMPLER4);
				pShaderShadow->EnableTexture(SHADER_SAMPLER5, true);
				pShaderShadow->EnableTexture(SHADER_SAMPLER6, true);
				pShaderShadow->EnableSRGBRead(SHADER_SAMPLER6, true);
				FogToBlack();
			}
			else
			{
				if (glass && !normals)
				{
					pShaderShadow->EnableBlending(true);
					pShaderShadow->BlendFunc(SHADER_BLEND_ONE, SHADER_BLEND_ONE_MINUS_SRC_ALPHA);
				}
				DefaultFog();
			}
			pShaderShadow->EnableDepthWrites(!lamp && !glass);
			pShaderShadow->EnableSRGBWrite(!normals);
			pShaderShadow->EnableAlphaWrites(!lamp && !glass);

			pShaderShadow->VertexShaderVertexFormat(VERTEX_POSITION | VERTEX_NORMAL | (brush ? 0 : VERTEX_FORMAT_COMPRESSED), brush ? 3 : 1, NULL, 0);
			pShaderShadow->SetVertexShader("luster_vs30", brush * VS_COMBOS);
			int ambient = pass == PASS_AMBIENT;
			pShaderShadow->SetPixelShader("luster_ps30", (filter + 3 * pass + 9 * (params[LUSTERARM]->IsTexture() || params[MRAOTEXTURE]->IsTexture()) + 18 * layers + 36 * (ambient && glass) + 72 * (ambient && brush) + 144 * wrinkles) * PS_COMBOS);

			PI_BeginCommandBuffer();
			PI_SetPixelShaderAmbientLightCube(PSREG_AMBIENT_CUBE);
			PI_SetPixelShaderLocalLighting(PSREG_LIGHT_INFO_ARRAY);
			PI_SetModulationPixelShaderDynamicState_LinearScale_ScaleInW(PSREG_DIFFUSE_MODULATION, pShaderShadow->GetLightMapScaleFactor());
			PI_EndCommandBuffer();
		}

		DYNAMIC_STATE
		{
			BindOr(SHADER_SAMPLER0, params, BASETEXTURE, pShaderAPI, TEXTURE_WHITE);
			BindOr(SHADER_SAMPLER1, params, LUSTER, pShaderAPI, TEXTURE_NORMALMAP_FLAT);
			BindOr(SHADER_SAMPLER2, params, ENVMAP, pShaderAPI, TEXTURE_BLACK);
			BindOr(SHADER_SAMPLER3, params, LUSTERGLOW, pShaderAPI, TEXTURE_BLACK);
			bool turnedAround = !params[LUSTERARM]->IsTexture() && params[MRAOTEXTURE]->IsTexture();
			BindOr(SHADER_SAMPLER10, params, turnedAround ? MRAOTEXTURE : LUSTERARM, pShaderAPI, TEXTURE_WHITE);
			BindOr(SHADER_SAMPLER11, params, LUSTERLAYERS, pShaderAPI, TEXTURE_WHITE);
			if (wrinkles)
			{
				BindOr(SHADER_SAMPLER8, params, COMPRESS, pShaderAPI, TEXTURE_WHITE);
				BindOr(SHADER_SAMPLER9, params, STRETCH, pShaderAPI, TEXTURE_WHITE);
				BindOr(SHADER_SAMPLER14, params, BUMPCOMPRESS, pShaderAPI, TEXTURE_NORMALMAP_FLAT);
				BindOr(SHADER_SAMPLER7, params, BUMPSTRETCH, pShaderAPI, TEXTURE_NORMALMAP_FLAT);
			}
			else
				BindOr(SHADER_SAMPLER8, params, INFRONT, pShaderAPI, TEXTURE_BLACK);
			if (brush)
				pShaderAPI->BindStandardTexture(SHADER_SAMPLER7, TEXTURE_LIGHTMAP_BUMPED);
			pShaderAPI->BindStandardTexture(SHADER_SAMPLER12, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0);

			FlashlightState_t light;
			VMatrix toLamp;
			ITexture *depth = NULL;
			if (lamp)
				light = pShaderAPI->GetFlashlightStateEx(toLamp, &depth);
			bool shadows = lamp && light.m_bEnableShadows && depth && g_pConfig->ShadowDepthTexture();

			SetVertexShaderTextureTransform(VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM);
			float eye[4] = { 0, 0, 0, 0 }, ahead[4] = { 0, 0, 0, 0 };
			pShaderAPI->GetWorldSpaceCameraPosition(eye);
			pShaderAPI->SetPixelShaderConstant(PSREG_EYEPOS_SPEC_EXPONENT, eye);
			pShaderAPI->GetWorldSpaceCameraDirection(ahead);
			for (int i = 0; i < 3; i++)
				ahead[i] /= pShaderAPI->GetFarZ();
			pShaderAPI->SetVertexShaderConstant(VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, ahead);

			// The same order as from c50 on in luster.hlsl
			float all[13][4];
			memset(all, 0, sizeof(all));
			all[0][0] = Number(params, LUSTERROUGHNESS);
			all[0][1] = Number(params, LUSTERMETAL);
			all[0][2] = Number(params, LUSTERDEPTH);
			float cut = Number(params, ALPHATESTREFERENCE);
			all[0][3] = !IS_FLAG_SET(MATERIAL_VAR_ALPHATEST) ? -1 : cut > 0 ? cut : 0.5f;
			float colour[3], second[3];
			params[COLOR]->GetVecValue(colour, 3);
			params[COLOR2]->GetVecValue(second, 3);
			for (int i = 0; i < 3; i++)
				all[1][i] = powf(MAX(colour[i] * second[i], 0.0f), 2.2f);
			all[1][3] = params[ALPHA]->GetFloatValue();
			params[LUSTERGLOWTINT]->GetVecValue(all[2], 3);
			for (int i = 0; i < 3; i++)
				all[2][i] *= Number(params, LUSTERGLOWSCALE);
			all[2][3] = (params[LUSTERGLOWBASE]->GetIntValue() ? 2 : 1) * (glass ? -1 : 1);
			params[SPECULAR_COLOR]->GetVecValue(all[3], 3);
			all[3][3] = clamp(Number(params, SPECULAR_WEIGHT), 0.0f, 1.0f) * Front(Number(params, SPECULAR_IOR));
			all[6][3] = Number(params, LUSTERROUGHEN);
			if (params[LUSTERPLAIN]->GetIntValue())
				all[0][0] = -all[0][0];
			float angle = DEG2RAD(Number(params, LUSTERANGLE));
			all[4][0] = clamp(Number(params, SPECULAR_ROUGHNESS_ANISOTROPY), 0.0f, 0.99f);
			all[4][1] = cosf(angle);
			all[4][2] = sinf(angle);
			all[4][3] = Number(params, LUSTERFLAKES);
			params[COAT_COLOR]->GetVecValue(all[5], 3);
			all[5][3] = Number(params, COAT_WEIGHT);
			all[6][0] = Number(params, COAT_ROUGHNESS);
			all[6][1] = Front(Number(params, COAT_IOR));
			all[6][2] = Number(params, COAT_DARKENING);
			params[FUZZ_COLOR]->GetVecValue(all[7], 3);
			all[7][3] = Number(params, FUZZ_WEIGHT);
			all[8][0] = Number(params, THIN_FILM_WEIGHT);
			all[8][1] = Number(params, THIN_FILM_THICKNESS) * 1000;
			all[8][2] = MAX(Number(params, THIN_FILM_IOR), 1.0f);
			all[8][3] = clamp(Number(params, FUZZ_ROUGHNESS), 0.02f, 1.0f);
			params[glass ? TRANSMISSION_COLOR : SUBSURFACE_COLOR]->GetVecValue(all[9], 3);
			all[9][3] = Number(params, glass ? TRANSMISSION_WEIGHT : SUBSURFACE_WEIGHT);
			int mips = 0;
			// env_cubemap is not a texture yet but a mark for the nearest one, which has no size to ask for
			ITexture *around = params[ENVMAP]->IsTexture() ? params[ENVMAP]->GetTextureValue() : NULL;
			if (around == (ITexture *)-1) mips = 7;
			else if (around)
				for (int w = around->GetMappingWidth(); w > 1; w >>= 1)
					mips++;
			all[10][0] = mips;
			all[10][1] = Number(params, LUSTERREFLECT);
			all[10][2] = Number(params, LUSTERCONTACT) * (lamp ? light.m_flAmbientOcclusion : 1.0f);
			all[10][3] = Number(params, LUSTERTHICKNESS);
			float turn = DEG2RAD(Number(params, LUSTERTURN));
			all[11][0] = Number(params, LUSTERAMBIENT);
			all[11][1] = cosf(turn);
			all[11][2] = sinf(turn);
			all[11][3] = Number(params, LUSTERGEM);
			all[12][0] = turnedAround;
			all[12][1] = turnedAround ? Number(params, METALNESSFACTOR) : 1;
			all[12][2] = turnedAround ? Number(params, AOFACTOR) : 1;
			pShaderAPI->SetPixelShaderConstant(50, all[0], ARRAYSIZE(all));

			ITexture *contact = pShaderAPI->GetTextureRenderingParameter(TEXTURE_RENDERPARM_AMBIENT_OCCLUSION);
			if (contact)
				BindTexture(SHADER_SAMPLER13, contact);
			else
				pShaderAPI->BindStandardTexture(SHADER_SAMPLER13, TEXTURE_WHITE);
			pShaderAPI->SetScreenSizeForVPOS();
			pShaderAPI->SetPixelShaderFogParams(PSREG_FOG_PARAMS);

			LightState_t lights = { 0 };
			if (lamp)
			{
				SetFlashLightColorFromState(light, pShaderAPI, false, PSREG_FLASHLIGHT_COLOR);
				BindTexture(SHADER_SAMPLER6, light.m_pSpotlightTexture, light.m_nSpotlightTextureFrame);
				if (shadows)
				{
					BindTexture(SHADER_SAMPLER4, depth, 0);
					pShaderAPI->BindStandardTexture(SHADER_SAMPLER5, TEXTURE_SHADOW_NOISE_2D);
				}
				float fade[4] = { light.m_fConstantAtten, light.m_fLinearAtten, light.m_fQuadraticAtten, light.m_FarZAtten };
				pShaderAPI->SetPixelShaderConstant(PSREG_FLASHLIGHT_ATTENUATION, fade);
				float at[4] = { light.m_vecLightOrigin.x, light.m_vecLightOrigin.y, light.m_vecLightOrigin.z, 0 };
				pShaderAPI->SetPixelShaderConstant(PSREG_FLASHLIGHT_POSITION_RIM_BOOST, at);
				pShaderAPI->SetPixelShaderConstant(PSREG_FLASHLIGHT_TO_WORLD_TEXTURE, toLamp.Base(), 4);
				float tweaks[4] = { ShadowFilterFromState(light), ShadowAttenFromState(light), 0, 0 };
				HashShadow2DJitter(light.m_flShadowJitterSeed, &tweaks[2], &tweaks[3]);
				pShaderAPI->SetPixelShaderConstant(PSREG_ENVMAP_TINT__SHADOW_TWEAKS, tweaks);
				SetupUberlightFromState(pShaderAPI, light);
			}
			else if (!brush)
				pShaderAPI->GetDX9LightState(&lights);

			pShaderAPI->SetVertexShaderIndex(brush ? 0 : (pShaderAPI->GetCurrentNumBones() > 0) + 2 * (int)vertexCompression);
			pShaderAPI->SetPixelShaderIndex(lights.m_nNumLights + 5 * shadows + 10 * (lamp && light.m_bUberlight));
		}
		Draw(!pShaderAPI || params[ALPHA]->GetFloatValue() > 0); // 0 hides it, as in the shaders SFM has
	}

	static float Front(float ior) { float f = (MAX(ior, 1.0f) - 1) / (MAX(ior, 1.0f) + 1); return f * f; }
	void BindOr(Sampler_t sampler, IMaterialVar **params, int i, IShaderDynamicAPI *pShaderAPI, StandardTextureId_t other)
	{
		if (params[i]->IsTexture())
			BindTexture(sampler, i, i == BASETEXTURE ? FRAME : -1);
		else
			pShaderAPI->BindStandardTexture(sampler, other);
	}
END_SHADER
