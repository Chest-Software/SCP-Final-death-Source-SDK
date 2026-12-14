GM.Name = "Containment Breach"

Breach = {
    channel = "breach_role",
    infectedClass = "npc_scp_infected_classd",
    touchRange = 42,
    attackRange = 84,
    dashSpeed = 620,
    dashCooldown = 4,
    conversionDelay = 1.5,
    roles = {
        class_d = {
            team = "human", color = { 239, 154, 83 },
            title = "Class D", title_ru = "Класс D",
            description = "A detainee assigned to testing.", description_ru = "Заключённый, назначенный на испытания.",
            model = "models/player/cheddar/class_d/class_d_art.mdl", health = 100,
        },
        guard = {
            team = "human", color = { 133, 187, 226 },
            title = "Security", title_ru = "Охрана",
            description = "An armed member of site security.", description_ru = "Вооружённый сотрудник охраны комплекса.",
            model = "models/hassty/scp/mtf_rus.mdl", health = 125,
            weapons = { "weapon_pistol", "weapon_smg1", "weapon_stunstick", "weapon_scp_keycard_3" },
            ammo = { Pistol = 36, SMG1 = 60 },
        },
        scientist = {
            team = "human", color = { 216, 224, 228 },
            title = "Scientist", title_ru = "Учёный",
            description = "A Foundation researcher.", description_ru = "Научный сотрудник Фонда.",
            model = "models/nostras/employee/male_01_employee.mdl", health = 85,
            weapons = { "weapon_scp_keycard_2" },
        },
        doctor = {
            team = "infected", color = { 207, 178, 145 },
            title = "SCP-049", title_ru = "SCP-049",
            description = "Touch converts humans. Primary attack strikes, secondary attack dashes.",
            description_ru = "Обращайте людей касанием. ЛКМ — удар, ПКМ — рывок.",
            model = "models/vinrax/player/scp049_player.mdl", health = 400,
            weapons = { "weapon_scp_049" },
        },
        infected = {
            team = "infected", color = { 220, 82, 84 },
            title = "SCP-049-2", title_ru = "SCP-049-2",
            description = "A victim reanimated by SCP-049.", description_ru = "Жертва, оживлённая SCP-049.",
            model = "models/scp/infected/class_d_art.mdl", health = 165,
            weapons = { "weapon_scp_zombie_fists" },
        },
    },
}

function GM:GetGameDescription()
    return self.Name
end

