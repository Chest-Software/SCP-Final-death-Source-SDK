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

			"GraphicsQuality"
			{
				"text" "#SCPVideo_Quality"
				"description" "#SCPVideo_Help"
				"type" "wheelywheel"
				"convar" "scp_graphics_quality"
				"options"
				{
					"0" "#SCPVideo_Low"
					"1" "#SCPVideo_Medium"
					"2" "#SCPVideo_High"
					"3" "#SCPVideo_Max"
					"4" "#SCPVideo_Custom"
				}
			}

			"Brightness"
			{
				"text" "#SCPVideo_Brightness"
				"description" "#SCPVideo_BrightnessHelp"
				"type" "slideyslide"
				"convar" "r_aces"
				"min" "50"
				"max" "160"
				"step" "5"
				"textprecision" "0"
			}

			"VerticalSync"
			{
				"text"			"#GameUI_Wait_For_VSync"
				"type"			"wheelywheel"
				"convar"		"mat_vsync"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"FrameGeneration"
			{
				"text"			"#ColdUI_FrameGeneration"
				"description" "#ColdFX_FG_help"
				"type"			"wheelywheel"
				"convar"		"r_framegen"

				"options"
				{
					"0"		"#gameui_disabled"
					"1" "Classic 2x"
					"2" "Flux 2x"
					"4" "Flux 4x"
				}
			}

			"FOV"
			{
				"text"			"#GameUI_FOV"
				"type"			"slideyslide"
				"convar"		"fov_desired"

				"min"			"75"
				"max"			"120"
				"step"			"5"

				"textprecision" "0"
			}

			"MotionBlur"
			{
				"text"			"#GameUI_MotionBlur"
				"type"			"wheelywheel"
				"convar"		"mat_motion_blur_enabled"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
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

			"TextureDetail"
			{
				"text"			"#GameUI_Texture_Detail"
				"type"			"wheelywheel"
				"convar"		"mat_picmip"

				"options"
				{
					"2"		"#gameui_low"
					"1"		"#gameui_medium"
					"0"		"#gameui_high"
					"-1"	"#gameui_ultra"
				}
			}

			"ModelDetail"
			{
				"text"			"#GameUI_Model_Detail"
				"type"			"wheelywheel"
				"convar"		"r_rootlod"

				"options"
				{
					"2"	"#gameui_low"
					"1"	"#gameui_medium"
					"0"	"#gameui_high"
				}
			}

			"ShaderDetail"
			{
				"text"			"#GameUI_Shader_Detail"
				"type"			"wheelywheel"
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
				"convar"		"_gamepadui_shadow_detail"

				"options"
				{
					"0"		"#gameui_low"
					"1"		"#gameui_medium"
					"2"		"#gameui_high"
				}
			}

			"Antialiasing"
			{
				"text"			"#GameUI_Antialiasing_Mode"
				"type"			"wheelywheel"
				"convar"		"_gamepadui_antialiasing"

				"options_from"	"antialiasing"
			}

			"HDR"
			{
				"text"			"#GameUI_HDR"
				"type"			"wheelywheel"
				"convar"		"mat_hdr_level"

				"options"
				{
					"0"		"#GameUI_hdr_level0"
					"1"		"#GameUI_hdr_level1"
					"2"		"#GameUI_hdr_level2"
				}
			}

			"ColorCorrection"
			{
				"text"			"#GameUI_Color_Correction"
				"type"			"wheelywheel"
				"convar"		"mat_colorcorrection"

				"options"
				{
					"0"		"#gameui_disabled"
					"1"		"#gameui_enabled"
				}
			}

			"MulticoreRendering"
			{
				"text"			"#GameUI_MulticoreRendering"
				"type"			"wheelywheel"
				"convar"		"mat_queue_mode"

				"options"
				{
					"0"		"#gameui_disabled"
					"-1"	"#gameui_enabled"
				}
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

            "FSR1"
			{
				"text"          "#ColdFX_Manual"
				"description" "#ColdFX_Manual_help"
				"type"          "slideyslide"
				"convar"        "mat_viewportscale"
				"min"           "1"
				"max"           "100"
				"step"          "1"
				"textprecision" "0"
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
		}
	}
	"ScreenFX"
	{
		"title" "#SCPVideo_FX"
		"alternating" "1"
		"items"
		{
			"r_scp_dynamic_light"
			{
				"text" "#SCPVideo_r_scp_dynamic_light"
				"type" "wheelywheel"
				"convar" "r_scp_dynamic_light"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_scp_soft_shadows"
			{
				"text" "#SCPVideo_r_scp_soft_shadows"
				"type" "wheelywheel"
				"convar" "r_scp_soft_shadows"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_scp_contact"
			{
				"text" "#SCPVideo_r_scp_contact"
				"type" "wheelywheel"
				"convar" "r_scp_contact"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_scp_ssgi"
			{
				"text" "#SCPVideo_r_scp_ssgi"
				"type" "wheelywheel"
				"convar" "r_scp_ssgi"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_gtao_enable"
			{
				"text" "#SCPVideo_r_gtao_enable"
				"type" "wheelywheel"
				"convar" "r_gtao_enable"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_gtao_quality"
			{
				"text" "#SCPVideo_r_gtao_quality"
				"type" "wheelywheel"
				"convar" "r_gtao_quality"
				"depends_on" "r_gtao_enable"
				"options"
				{
					"0" "#SCPVideo_Low"
					"1" "#SCPVideo_Medium"
					"2" "#SCPVideo_High"
					"3" "#SCPVideo_Max"
				}
			}

			"Reflections"
			{
				"text" "#SCPVideo_Reflect"
				"type" "slideyslide"
				"convar" "r_scp_reflections"
				"min" "0"
				"max" "3"
				"step" "0.1"
				"textprecision" "1"
			}

			"r_volumetric_enable"
			{
				"text" "#SCPVideo_r_volumetric_enable"
				"type" "wheelywheel"
				"convar" "r_volumetric_enable"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_volumetric_quality"
			{
				"text" "#SCPVideo_r_volumetric_quality"
				"type" "wheelywheel"
				"convar" "r_volumetric_quality"
				"depends_on" "r_volumetric_enable"
				"options"
				{
					"0" "#SCPVideo_Low"
					"1" "#SCPVideo_Medium"
					"2" "#SCPVideo_High"
					"3" "#SCPVideo_Max"
				}
			}

			"r_volumetric_shadows"
			{
				"text" "#SCPVideo_r_volumetric_shadows"
				"type" "wheelywheel"
				"convar" "r_volumetric_shadows"
				"depends_on" "r_volumetric_enable"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_hdr"
			{
				"text" "#SCPVideo_r_hdr"
				"type" "wheelywheel"
				"convar" "r_hdr"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_bloom_pyramid"
			{
				"text" "#SCPVideo_r_bloom_pyramid"
				"type" "wheelywheel"
				"convar" "r_bloom_pyramid"
				"options"
				{
					"0" "#gameui_disabled"
					"1" "#gameui_enabled"
				}
			}

			"r_auto_exposure"
			{
				"text" "#SCPVideo_r_auto_exposure"
				"type" "wheelywheel"
				"convar" "r_auto_exposure"
				"depends_on" "r_scp_dynamic_light"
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