return {
    name = "Containment Breach",
    name_ru = "Нарушение условий содержания",
    description = "Escape the facility, protect personnel, or hunt survivors as an infected.",
    description_ru = "Покиньте комплекс, защитите персонал или охотьтесь на выживших за заражённого.",
    order = 2,
    coop = true,
    min_players = 1,
    max_players = 4,
    default_players = 4,
    badge = "CONTAINMENT BREACH",
    badge_ru = "НАРУШЕНИЕ СОДЕРЖАНИЯ",
    background = "",
    logo = "gamepadui/scp_final_death",
    logo_uv_width = 0.52099609375,
    logo_uv_height = 0.935546875,
    all_maps = false,
    maps = {
        { map = "dm_lockdown", title = "Lockdown", title_ru = "Карантин", image = "vgui/maps/dm_lockdown" },
        { map = "rp_scp_site19", title = "Site-19", title_ru = "Зона 19", image = "vgui/maps/scp_site19_a1" },
    },
    news = { enabled = true, local_file = "gamepadui/news.vdf" },
}

