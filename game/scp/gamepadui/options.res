"Options"
{
	"Difficulty"
	{
		"title"			"#ColdFX_DifficultyTab"
		"alternating"   "0"
		"horizontal"	"1"
		"items"
		{
			"Easy"
			{
				"text"			"#SCP_DifficultySafe"
				"description"	"#GameUI_EasyDescription"
				"type"			"skillyskill"
				"image"			"gamepadui/easy"
				"skill"			"1"
			}

			"Medium"
			{
				"text"			"#SCP_DifficultyEuclid"
				"description"	"#GameUI_NormalDescription"
				"type"			"skillyskill"
				"image"			"gamepadui/medium"
				"skill"			"2"
			}

			"Hard"
			{
				"text"			"#SCP_DifficultyKeter"
				"description"	"#GameUI_HardDescription"
				"type"			"skillyskill"
				"image"			"gamepadui/hard"
				"skill"			"3"
			}
		}
	}
	"Keyboard"
	{
		"title"			"#GameUI_Keyboard"
		"items_from"	"keyboard"
		"alternating"   "1"
		"items"
		{
			"DeveloperConsole"
			{
				"text"         "#ColdUI_DeveloperConsole"
				"type"         "wheelywheel"
				"convar"       "scp_console_enabled"
				"instantapply" "1"
				"options"
				{
					"0" "#GameUI_Disabled"
					"1" "#GameUI_Enabled"
				}
			}
		}
	}
	"Mouse"
	{
		"title"			"#GameUI_Mouse"
		"alternating"   "1"
		"items"
		{
			"ReverseMouse"
			{
				"text"			"#GameUI_ReverseMouse"
				"type"			"wheelywheel"
				"convar"		"m_pitch"
				"signonly"		"1"

				"options"
				{
					"1"		"#gameui_disabled"
					"-1"	"#gameui_enabled"
				}
			}

			"MouseFilter"
			{
				"text"			"#GameUI_MouseFilter"
				"type"			"wheelywheel"
				"convar"		"m_filter"

				"options"
				{
					"0"	"#gameui_disabled"
					"1"	"#gameui_enabled"
				}
			}

			"MouseSensitivity"
			{
				"text"			"#GameUI_MouseSensitivity"
				"type"			"slideyslide"
				"convar"		"sensitivity"

				"min"			"0.1"
				"max"			"6.0"
				"step"			"0.1"

				"textprecision" "2"
			}

			"RawInput"
			{
				"text"			"#GameUI_MouseRaw"
				"type"			"wheelywheel"
				"convar"		"m_rawinput"

				"options"
				{
					"0"	"#gameui_disabled"
					"1"	"#gameui_enabled"
				}
			}

			"MouseAcceleration"
			{
				"text"			"#GameUI_MouseAcceleration"
				"type"			"wheelywheel"
				"convar"		"m_customaccel"

				"options"
				{
					"0"	"#gameui_disabled"
					"1"	"#gameui_enabled"
				}
			}

			"MouseAccelerationExponent"
			{
				"text"			""
				"type"			"slideyslide"
				"convar"		"m_customaccel_exponent"

				"min"			"1.0"
				"max"			"1.4"
				"step"			"0.05"

				"depends_on"	"m_customaccel"

				"textprecision" "2"
			}
		}
	}
	"Audio"
	{
		"title"			"#GameUI_Audio"
		"alternating"   "1"
		"items"
		{
			"SFXSlider"
			{
				"text"			"#GameUI_SoundEffectVolume"
				"type"			"slideyslide"
				"convar"		"volume"
				"instantapply"	"1"

				"min"			"0.0"
				"max"			"1.0"
				"step"			"0.1"
			}

			"MusicSlider"
			{
				"text"			"#GameUI_MusicVolume"
				"type"			"slideyslide"
				"convar"		"snd_musicvolume"
				"instantapply"	"1"

				"min"			"0.0"
				"max"			"1.0"
				"step"			"0.1"
			}

			"SpeakerConfiguration"
			{
				"text"			"#GameUI_SpeakerConfiguration"
				"type"			"wheelywheel"
				"convar"		"snd_surround_speakers"

				"options"
				{
					"0"	"#GameUI_Headphones" [!$POSIX]
					"2"	"#GameUI_2Speakers"
					"4"	"#GameUI_4Speakers" [!$POSIX]
					"5"	"#GameUI_5Speakers" [!$POSIX]
					"7"	"#GameUI_7Speakers" [!$POSIX]
				}
			}

			"SoundQuality"
			{
				"text"			"#GameUI_SoundQuality"
				"type"			"wheelywheel"
				"convar"		"_gamepadui_sound_quality"

				"options"
				{
					"0"	"#GameUI_Low"
					"1"	"#GameUI_Medium"
					"2"	"#GameUI_High"
				}
			}

			"CloseCaption"
			{
				"text"			"#GameUI_CloseCaptions_Checkbox"
				"type"			"wheelywheel"
				"convar"		"_gamepadui_closecaptions"

				"options"
				{
					"0"	"#GameUI_NoClosedCaptions"
					"1"	"#GameUI_Subtitles"
					"2"	"#GameUI_SubtitlesAndSoundEffects"
				}
			}

			"LoseFocus"
			{
				"text"			"#GameUI_SndMuteLoseFocus"
				"type"			"wheelywheel"
				"convar"		"snd_mute_losefocus"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"OpenTechCredits"
			{
				"text"			"#GameUI_ThirdPartyTechCredits"
				"type"			"button"
				"command"		"open_techcredits"
			}
		}
	}
	"Video"
	{
		"title"			"#GameUI_Video"
		"alternating"   "1"
		"items"
		{
			"Resolution"
			{
				"text"			"#GameUI_Resolution"
				"type"			"wheelywheel"
				"convar"		"_gamepadui_resolution"

				"options_from"	"resolutions"
			}

			"AspectRatio"
			{
				"text"			"#GameUI_AspectRatio"
				"type"			"wheelywheel"

				"convar"		"_gamepadui_aspectratio"
				"instantapply"	"1"
				"options"
				{
					"0"			"#GameUI_AspectNormal"
					"1"			"#GameUI_AspectWide16x9"
					"2"			"#GameUI_AspectWide16x10"
				}
			}

			"DisplayMode"
			{
				"text"			"#GameUI_DisplayMode"
				"type"			"wheelywheel"
				"convar"		"_gamepadui_displaymode"
				"instantapply"	"1"

				"options_from"	"displaymode"
			}

			"HUDAspectRatio"
			{
				"text"			"#GameUI_HUDAspectRatio"
				"type"			"wheelywheel"

				"convar"		"_gamepadui_hudaspect"
				"instantapply"	"1"
				"options"
				{
					"0"			"#GameUI_Achievement_Unlocked"
					"1"			"#GameUI_AspectNormal"
					"2"			"#GameUI_AspectWide16x9"
					"3"			"#GameUI_AspectWide16x10"
				}
			}

			"DepthOfField"
			{
				"text"			"#SCPUI_DepthOfField"
				"type"			"wheelywheel"
				"convar"		"scp_dof"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"DynamicShadows"
			{
				"text"			"#SCPUI_DynamicShadows"
				"type"			"wheelywheel"
				"convar"		"r_flashlightdepthtexture"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"AdvancedHeader"
			{
				"text"			"#GameUI_AdvancedNoEllipsis"
				"type"			"headeryheader"
				"advanced"		"1"
			}

			"ModelDetail"
			{
				"text"			"#GameUI_Model_Detail"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"r_rootlod"

				"options"
				{
					"2"	"#gameui_low"
					"1"	"#gameui_medium"
					"0"	"#gameui_high"
				}
			}

			"TextureDetail"
			{
				"text"			"#GameUI_Texture_Detail"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_picmip"

				"options"
				{
					"2"		"#gameui_low"
					"1"		"#gameui_medium"
					"0"		"#gameui_high"
					"-1"	"#gameui_ultra"
				}
			}

			"ShaderDetail"
			{
				"text"			"#GameUI_Shader_Detail"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_reducefillrate"

				"options"
				{
					"1"		"#gameui_low"
					"0"		"#gameui_high"
				}
			}

			"WaterDetail"
			{
				"text"			"#GameUI_Water_Detail"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"_gamepadui_water_detail"

				"options"
				{
					"0"		"#gameui_noreflections"
					"1"		"#gameui_reflectonlyworld"
					"2"		"#gameui_reflectall"
				}
			}

			"ShadowDetail"
			{
				"text"			"#GameUI_Shadow_Detail"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"_gamepadui_shadow_detail"

				"options"
				{
					"0"		"#gameui_low"
					"1"		"#gameui_medium"
					"2"		"#gameui_high"
				}
			}

			"ColorCorrection"
			{
				"text"			"#GameUI_Color_Correction"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_colorcorrection"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"Antialiasing"
			{
				"text"			"#GameUI_Antialiasing_Mode"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"_gamepadui_antialiasing"

				"options_from"	"antialiasing"
			}

			"Scaling"
			{
				"text" "#ColdFX_Scaling"
				"type" "headeryheader"
			}

			"r_dynamic_resolution"
			{
				"text" "#ColdFX_r_dynamic_resolution"
				"type" "wheelywheel"
				"convar" "r_dynamic_resolution"
				"description" "#ColdFX_r_dynamic_resolution_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_drs_target"
			{
				"text" "#ColdFX_r_drs_target"
				"type" "slideyslide"
				"convar" "r_drs_target"
				"description" "#ColdFX_r_drs_target_help"
				"min" "20"
				"max" "240"
				"step" "1"
				"textprecision" "0"
			}

			"r_drs_load"
			{
				"text" "#ColdFX_r_drs_load"
				"type" "slideyslide"
				"convar" "r_drs_load"
				"description" "#ColdFX_r_drs_load_help"
				"min" "50"
				"max" "100"
				"step" "1"
				"textprecision" "0"
			}

			"r_drs_min"
			{
				"text" "#ColdFX_r_drs_min"
				"type" "slideyslide"
				"convar" "r_drs_min"
				"min" "50"
				"max" "100"
				"step" "1"
				"textprecision" "0"
			}

			"r_drs_max"
			{
				"text" "#ColdFX_r_drs_max"
				"type" "slideyslide"
				"convar" "r_drs_max"
				"min" "50"
				"max" "100"
				"step" "1"
				"textprecision" "0"
			}

			"r_reflex"
			{
				"text" "#ColdFX_r_reflex"
				"type" "wheelywheel"
				"convar" "r_reflex"
				"description" "#ColdFX_r_reflex_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#ColdFX_Markers"
					"2" "#ColdFX_Latency"
				}
			}

			"r_frame_pacing"
			{
				"text" "#ColdFX_r_frame_pacing"
				"type" "wheelywheel"
				"convar" "r_frame_pacing"
				"description" "#ColdFX_r_frame_pacing_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_screenfx_profile"
			{
				"text" "#ColdFX_r_screenfx_profile"
				"type" "wheelywheel"
				"convar" "r_screenfx_profile"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#ColdFX_Console"
					"2" "#ColdFX_Panel"
				}
			}

			"FluxMethod"
            {
                "text" "#Flux_Method"
                "type" "wheelywheel"
                "convar" "r_flux_ai"
                "options" { "0" "FSR 1" "1" "Flux AI" }
            }
            "FluxQuality"
            {
                "text" "#Flux_Quality"
                "type" "wheelywheel"
                "convar" "r_flux_quality"
                "options" { "0" "Performance" "1" "Balanced" "2" "Quality" }
            }
            "FluxSharp"
            {
                "text" "#Flux_Sharp"
                "type" "slideyslide"
                "convar" "r_flux_sharp"
                "min" "0"
                "max" "100"
                "step" "1"
                "textprecision" "0"
            }
            "FSR1"
			{
				"text"          "#ColdFX_Manual"
				"description" "#ColdFX_Manual_help"
				"type"          "slideyslide"
				"advanced"      "1"
				"convar"        "mat_viewportscale"
				"min"           "1"
				"max"           "100"
				"step"          "1"
				"textprecision" "0"
			}

			"FrameGeneration"
			{
				"text"			"#ColdUI_FrameGeneration"
				"description" "#ColdFX_FG_help"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"r_framegen"

				"options"
				{
					"0"		"#gameui_disabled"
					"1" "Classic 2x"
					"2" "Flux 2x"
					"4" "Flux 4x"
				}
			}

			"VerticalSync"
			{
				"text"			"#GameUI_Wait_For_VSync"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_vsync"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"MotionBlur"
			{
				"text"			"#GameUI_MotionBlur"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_motion_blur_enabled"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}


			"FOV"
			{
				"text"			"#GameUI_FOV"
				"type"			"slideyslide"
				"convar"		"fov_desired"
				"advanced"		"1"

				"min"			"75"
				"max"			"120"
				"step"			"5"

				"textprecision" "0"
			}

			"MulticoreRendering"
			{
				"text"			"#GameUI_MulticoreRendering"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_queue_mode"

				"options"
				{
					"0"		"#gameui_disabled"
					"-1"	"#gameui_enabled"
				}
			}

			"HDR"
			{
				"text"			"#GameUI_HDR"
				"type"			"wheelywheel"
				"advanced"		"1"
				"convar"		"mat_hdr_level"

				"options"
				{
					"0"		"#GameUI_hdr_level0"
					"1"		"#GameUI_hdr_level1"
					"2"		"#GameUI_hdr_level2"
				}
			}
		}
	}
	"ScreenFX"
	{
		"title" "#SCPFX_Tab"
		"alternating" "1"
		"items"
		{
			"Color"
			{
				"text" "#ColdFX_Color"
				"type" "headeryheader"
			}

			"r_aces"
			{
				"text" "#ColdFX_r_aces"
				"type" "slideyslide"
				"convar" "r_aces"
				"description" "#ColdFX_r_aces_help"
				"min" "0"
				"max" "8"
				"step" "0.1"
				"textprecision" "1"
			}

			"r_hdr"
			{
				"text" "#ColdFX_r_hdr"
				"type" "wheelywheel"
				"convar" "r_hdr"
				"description" "#ColdFX_r_hdr_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_blue_noise"
			{
				"text" "#ColdFX_r_blue_noise"
				"type" "slideyslide"
				"convar" "r_blue_noise"
				"description" "#ColdFX_r_blue_noise_help"
				"min" "0"
				"max" "2"
				"step" "0.1"
				"textprecision" "1"
			}

			"r_bloom_pyramid"
			{
				"text" "#ColdFX_r_bloom_pyramid"
				"type" "wheelywheel"
				"convar" "r_bloom_pyramid"
				"description" "#ColdFX_r_bloom_pyramid_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_grade_lut"
			{
				"text" "#ColdFX_r_grade_lut"
				"type" "wheelywheel"
				"convar" "r_grade_lut"
				"description" "#ColdFX_r_grade_lut_help"
				"options_from" "luts"
			}

			"r_grade_amount"
			{
				"text" "#ColdFX_r_grade_amount"
				"type" "slideyslide"
				"convar" "r_grade_amount"
				"min" "0"
				"max" "100"
				"step" "1"
				"textprecision" "0"
			}

			"Adapt"
			{
				"text" "#ColdFX_Adapt"
				"type" "headeryheader"
			}

			"r_auto_exposure"
			{
				"text" "#ColdFX_r_auto_exposure"
				"type" "wheelywheel"
				"convar" "r_auto_exposure"
				"description" "#ColdFX_r_auto_exposure_help"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_exposure_speed"
			{
				"text" "#ColdFX_r_exposure_speed"
				"type" "slideyslide"
				"convar" "r_exposure_speed"
				"description" "#ColdFX_r_exposure_speed_help"
				"min" "0"
				"max" "12"
				"step" "0.1"
				"textprecision" "1"
			}

			"mat_autoexposure_min"
			{
				"text" "#ColdFX_mat_autoexposure_min"
				"type" "slideyslide"
				"convar" "mat_autoexposure_min"
				"min" "0.001"
				"max" "32"
				"step" "0.01"
				"textprecision" "3"
			}

			"mat_autoexposure_max"
			{
				"text" "#ColdFX_mat_autoexposure_max"
				"type" "slideyslide"
				"convar" "mat_autoexposure_max"
				"min" "0.001"
				"max" "32"
				"step" "0.01"
				"textprecision" "3"
			}

			"GTAOHeader"
			{
				"text" "#SCPFX_GTAOHeader"
				"type" "headeryheader"
			}

			"gtao_quality"
			{
				"text" "#SCPFX_gtao_quality"
				"type" "wheelywheel"
				"convar" "r_gtao_quality"
				"options"
				{
					"0" "#SCPFX_Low"
					"1" "#SCPFX_Medium"
					"2" "#SCPFX_High"
					"3" "#SCPFX_Ultra"
				}
			}

			"gtao_halfres"
			{
				"text" "#SCPFX_gtao_halfres"
				"type" "wheelywheel"
				"convar" "r_gtao_halfres"
				"options"
				{
					"0" "#SCPFX_Full"
					"1" "#SCPFX_Half"
				}
			}

			"gtao_temporal"
			{
				"text" "#SCPFX_gtao_temporal"
				"type" "wheelywheel"
				"convar" "r_gtao_temporal"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"FogHeader"
			{
				"text" "#SCPFX_FogHeader"
				"type" "headeryheader"
			}

			"volumetric_quality"
			{
				"text" "#SCPFX_volumetric_quality"
				"type" "wheelywheel"
				"convar" "r_volumetric_quality"
				"options"
				{
					"0" "#SCPFX_Eighth"
					"1" "#SCPFX_Quarter"
					"2" "#SCPFX_Half"
					"3" "#SCPFX_Full"
				}
			}

			"volumetric_steps"
			{
				"text" "#SCPFX_volumetric_steps"
				"type" "wheelywheel"
				"convar" "r_volumetric_steps"
				"options"
				{
					"8" "8"
					"16" "16"
					"32" "32"
					"64" "64"
				}
			}

			"volumetric_lights"
			{
				"text" "#SCPFX_volumetric_lights"
				"type" "wheelywheel"
				"convar" "r_volumetric_lights"
				"options"
				{
					"0" "0"
					"1" "1"
					"2" "2"
					"3" "3"
					"4" "4"
				}
			}

			"volumetric_shadows"
			{
				"text" "#SCPFX_volumetric_shadows"
				"type" "wheelywheel"
				"convar" "r_volumetric_shadows"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"volumetric_temporal"
			{
				"text" "#SCPFX_volumetric_temporal"
				"type" "wheelywheel"
				"convar" "r_volumetric_temporal"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}
		}
	}
	"SteamInput"
	{
		"title"			"Steam Input"
		"alternating"   "0"
		"items"
		{
			"OpenSteamInput"
			{
				"text"			"#Deck_Open_Steam_Input"
				"type"			"button"
				"command"		"open_steaminput"
			}
		}
	}
}