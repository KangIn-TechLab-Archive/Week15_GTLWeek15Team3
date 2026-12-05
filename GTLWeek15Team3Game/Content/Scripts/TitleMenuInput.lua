local View = "UI/TitleMenu.masset"
local List = "MainMenu"
local InitialItem = 1
local Pending = false
local InputCaptured = false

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
    elseif Action == "Down" then
        UI.ListNext(View, List)
    elseif Action == "Cancel" then
        UI.ListSelect(View, List, InitialItem)
    elseif Action == "Confirm" then
        local _, Item = UI.ListConfirm(View, List)
        if Item == "NEW GAME" then
            Pending = World.RequestLevelTransitionWithLoadingScreen("Maps/Field.masset")
        elseif Item == "QUIT GAME" then
            World.EndPlay()
        end
    end
end

function BeginPlay()
    UI.SetDesignHeight(900)
    if not UI.Show(View, 20) then return end
    UI.ListSetItems(View, List, { "NEW GAME", "QUIT GAME" })
    UI.ListSelect(View, List, InitialItem)
    InputCaptured = UI.SetMenuInputEnabled(true)
end

function Tick()
    if not UI.IsShown(View) then return end
    if not InputCaptured then InputCaptured = UI.SetMenuInputEnabled(true) end
    if Pending then
        if not World.GetLastLevelTransitionError() then return end
        Pending = false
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
    UI.Remove(View)
end
