# NPC и карты Mallet

## Карта и интерфейс

[Руководство разработчика](../../../../public/sourceui/Guide.ru.md) содержит пример HUD для трёх клиентских вкладок Mallet и серверный пример создания NPC у info_target с именем entry. Для HUD откройте главу 1, для NPC — главу 9.

В текущей версии Mallet при публикации формирует загрузчик lua/game/server/mallet_<карта>.lua и сверяет maps/<карта>.lua с локально утверждённой копией. Изменённый серверный файл нужно публиковать заново. Загрузчик пропускает фоновые карты и восстановление сохранений. На сервере доступны npc, scripted_ents, hook, gEntList и игровые объекты. Для создания NPC около объектов VMF используйте Think после появления нужного объекта и снимайте хук после создания. Не регистрируйте новый класс в файле карты, если он требуется ещё до загрузки карты при разборе BSP. Такой класс разместите в lua/npcs/.

При публикации клиентского Lua Mallet устанавливает загрузчик в lua/game/client и сценарий в lua/mallet. Для доступа к HTML в клиентской вкладке используйте local map = ... и map.html. Главное меню до запуска карты настраивается через lua/menu. Публикация предназначена для локальной игры.

## Собственные NPC

Механика SCP находится в lua/npcs/scp_infected.lua. Классы npc_scp_infected, npc_scp_infected_classd, npc_scp_infected_classd_masked, npc_scp_infected_staff, npc_scp_infected_staff_masked и npc_scp049 используют общий исполнитель движения Source. NPC режима drill наследует класс с маской. Штатный ИИ Half-Life 2 не менялся.

~~~lua
local ENT = {
    Type = "ai",
    Base = "npc_scp_infected_staff",
    PrintName = "Лаборант",
    StartHealth = 150,
    WalkSpeed = 100,
    RunSpeed = 225,
    MeleeRange = 80,
    Damage = 16,
    Recovery = 0.55,
    HitFraction = 0.42
}
function ENT:ChooseTactic(known, age, chase, following, followers)
    if not known and not following then return npc.Tactic.Patrol end
    return ENT.BaseClass.ChooseTactic(self,known,age,chase,following,followers)
end
scripted_ents.Register(ENT,"npc_lab_staff")
~~~

Параметры WalkSpeed и RunSpeed задают скорость в единицах Source за секунду. При их отсутствии действуют серверные настройки scp_ai. MeleeRange задаёт дальность начала атаки. Recovery задаёт паузу в секундах, HitFraction определяет долю цикла анимации для проверки попадания. Поле Model имеет приоритет над списком случайных лиц. Проверьте, что модель содержит нужные анимации.

* ChooseTactic выбирает Follow, Pursue, Search, Hold, Retreat, Patrol либо Home из npc.Tactic. PlanMovement получает снимок состояния и возвращает его с полями goal (Vector), run (boolean), tolerance (радиус), plan (тактика). Для точечной настройки используйте FormationGoal, SearchGoal, CoverGoal и Patrol. В s.contact поступает последняя известная позиция.
* s.probe(self, point, mode) проверяет точку на земле. 0 проверяет свободное место, 1 дополнительно проверяет прямой проход, 2 возвращает вторым значением наличие укрытия. Неуспешная проверка не возвращает точку.
* PlanSquad управляет местами в строю, сменой охраны, возвратом и защитой. У командира доступны GuardCount, CommandFollower, RecruitRadius и RecallTime. Лимит отряда составляет 12 подчинённых. Приказы перечислены в npc.Order.
* AcceptReport, AcceptSound и LookAround управляют реакцией на сообщения, шум и потерю цели. MayFight возвращает true или false. MeleeDamage возвращает величину урона. События Initialize, Think, OnTakeDamage, OnKilled и OnRemove доступны через реестр NPC.
* В C++ остались получение информации от сенсоров Source, физические проверки, проверка допустимости целей и попаданий, передвижение по маршруту, исполнение задач, анимации и хранение состояния. Это API проекта с синтаксисом в стиле GMod. Полной совместимости с аддонами GMod нет.
