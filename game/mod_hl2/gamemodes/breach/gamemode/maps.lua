-- Each map's spawn table defines one point per role as { x, y, z, yaw }.
-- yaw is the direction in degrees the player faces after spawning.
Breach.maps = {
    dm_lockdown = {
        duration = 360,
        spawn = {
            class_d = { -3736, 1451, 9, 32 },
            guard = { -3880, 4951, 73, 0 },
            scientist = { -2843, 1927, 5, 183 },
            doctor = { -3667, 3439, 12, 0 },
            infected = { -3667, 3439, 12, 0 },
        },
        exit = { -4067, 5622, 12 },
        radius = 100,
    },
    rp_scp_site19 = {
        duration = 900,
        spawn = {
            class_d = { -600, -3817, -9095, 90 },
            guard = { -360, -1882, -9035, 270 },
            scientist = { -1320, -1882, -9035, 270 },
            doctor = { -3040, 2530, -11217, 270 },
            infected = { -680, -1882, -9035, 270 },
        },
        -- Gate B's surface elevator arrival.
        exit = { -5361, 10407, -1751 },
        radius = 88,
    },
    infected_test = {
        duration = 120,
        spawn = {
            class_d = { 0, -280, 4, 90 },
            guard = { -140, -250, 4, 90 },
            scientist = { 140, -250, 4, 90 },
            doctor = { 100, 160, 4, 270 },
            infected = { -100, 160, 4, 270 },
        },
        exit = { 100, 290, 4 },
        radius = 72,
    },
}

