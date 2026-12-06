local View = "UI/TitleMenu.masset"
local List = "MainMenu"
local Field = "Maps/Field.masset"
local StartKey = "TitleMenu.StartField"
local InitialItem = 1
local InputCaptured = false
local MenuShown = false
local FinishStart = false
-- 메뉴 항목을 옮길 때 짧은 "띡" 소리
local MoveSound = "Audio/UI/MenuMove.wav"

local PhysicalKeys = {
    { Action = "Up", Key = Key.W },
    { Action = "Up", Key = Key.Up },
    { Action = "Up", Key = Key.GamepadUp },
    { Action = "Down", Key = Key.S },
    { Action = "Down", Key = Key.Down },
    { Action = "Down", Key = Key.GamepadDown },
    { Action = "Confirm", Key = Key.Space },
    { Action = "Confirm", Key = Key.Enter },
    { Action = "Confirm", Key = Key.GamepadA },
    { Action = "Cancel", Key = Key.Backspace },
    { Action = "Cancel", Key = Key.Escape },
    { Action = "Cancel", Key = Key.GamepadB },
}

local function HandleAction(Action)
    if Action == "Up" then
        UI.ListPrevious(View, List)
        Audio.PlaySound(MoveSound, 0.6)
    elseif Action == "Down" then
        UI.ListNext(View, List)
        Audio.PlaySound(MoveSound, 0.6)
    elseif Action == "Cancel" then
        UI.ListSelect(View, List, InitialItem)
    elseif Action == "Confirm" then
        local _, Item = UI.ListConfirm(View, List)
        if Item == "NEW GAME" then
            if World.RequestLevelTransitionWithLoadingScreen(Field) then
                World.FieldNewGamePending = true
                World.SetSessionValue(StartKey, "Pending")
            end
        elseif Item == "QUIT GAME" then
            World.EndPlay()
        end
    end
end

function BeginPlay()
    local Phase = World.GetSessionValue(StartKey)
    if Phase == "Playing" then return end
    if Phase == "Pending" and not World.FieldNewGamePending then
        if not World.GetLastLevelTransitionError() then
            FinishStart = true
            return
        end
        World.SetSessionValue(StartKey, "")
    end

    UI.SetDesignHeight(900)
    MenuShown = UI.Show(View, 20)
    if not MenuShown then return end
    UI.ListSetItems(View, List, { "NEW GAME", "QUIT GAME" })
    UI.ListSelect(View, List, InitialItem)
    InputCaptured = UI.SetMenuInputEnabled(true)
end

function Tick()
    if FinishStart then
        if World.GetProjectPhase and World.GetProjectPhase() and not World.NotifyFieldNewGameReady() then
            return
        end
        -- Commit after the destination starts ticking so a failed load can restore the title.
        World.SetSessionValue("Ossuary.BossDoorKills", "")
        World.SetSessionValue("Ossuary.BossIntroSeen", "")
        World.SetSessionValue("Ossuary.BossReturnPending", "")
        World.SetSessionValue("Ossuary.ClearTime", "")
        World.SetSessionValue("Ossuary.FieldSeconds", "")
        World.SetSessionValue(StartKey, "Playing")
        FinishStart = false
    end
    if not MenuShown or not UI.IsShown(View) then return end
    if not InputCaptured then InputCaptured = UI.SetMenuInputEnabled(true) end
    if World.FieldNewGamePending then
        if not World.GetLastLevelTransitionError() then return end
        World.FieldNewGamePending = nil
        World.SetSessionValue(StartKey, "")
    end
    for _, Binding in ipairs(PhysicalKeys) do
        if Input.WasPressed(Binding.Key) then
            HandleAction(Binding.Action)
            return
        end
    end
end

function EndPlay()
    if InputCaptured then UI.SetMenuInputEnabled(false) end
    if MenuShown then UI.Remove(View) end
end
