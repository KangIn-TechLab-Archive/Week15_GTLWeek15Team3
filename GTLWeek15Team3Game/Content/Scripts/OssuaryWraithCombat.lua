-- 망령 한 기의 공격·피격 상태 관리. 추적 Lua는 시도 시점을 제공하고, 실제 체력 변경과 사망 확정은 GAS 담당
local Health = "UCharacterBaseAttributeSet.Health"
local MaxHealth = "UCharacterBaseAttributeSet.MaxHealth"
-- 예고는 좁은 정면(2.05m·좌우 30도)에서만 시작. 팔이 닿는 타격 시점에는 2.10m·좌우 55도로 재검사
local StartRange, HitRange = 2.05, 2.10
local StartDot, HitDot = math.cos(math.rad(30)), math.cos(math.rad(55))
local Damage, Rest = 8, 0.75
local ArmFoldSound = "Temple/Audio/KindredArmFold.wav"
local BladeSwingSound = "Temple/Audio/KindredBladeSwing.wav"
local Id, ASC, Mesh, Capsule, Path, TargetId, Cooldown
-- UUID는 같은 석관 액터의 주소, LifeId는 같은 액터가 몇 번째로 등장했는지 나타내는 번호
-- 최초 노출 전에는 LifeId 없이 대기. 이때 외부 효과로 쓰러져도 처치 집계에서 제외
local Combat = { State = "Dormant" }

local function InArc(Pawn, Range, MinDot)
    -- 캡슐 하단 높이 차가 0.8m를 넘으면 위아래 층으로 판정. 계단의 작은 단차는 허용
    local TargetCapsule = Pawn:GetComponentByClass("UCapsuleComponent")
    if not TargetCapsule then return false end
    local Feet, TargetFeet = Capsule:GetWorldBounds(), TargetCapsule:GetWorldBounds()
    local Offset = Pawn:GetActorLocation() - Actor:GetActorLocation()
    local Distance = math.sqrt(Offset.x ^ 2 + Offset.y ^ 2)
    if math.abs(Feet.z - TargetFeet.z) > 0.8 or Distance > Range then return false end
    -- 액터 정면과 표적까지의 수평 변위 내적을 거리 × 허용 각도의 코사인과 비교
    local Yaw = math.rad(Actor:GetActorTransform():GetRotator().Yaw)
    return Offset.x * math.cos(Yaw) + Offset.y * math.sin(Yaw) >= Distance * MinDot
end

local function DamageEffect(Pawn)
    -- 예고와 타격 시점마다 현재 Pawn의 ASC를 다시 조회. 헌터는 PlayerState, 데모 Pawn은 자체 ASC 사용
    local Target = Pawn:FindAbilitySystem()
    if not Target then return end
    -- 체력 세트마다 피해 효과·입력 태그가 한 쌍. 두 세트를 모두 가진 Pawn은 공용 체력에만 피해 적용
    -- 사망 태그와 현재 체력을 함께 검사해 사망 이벤트 처리 중에도 새 타격 차단
    if Target:HasAttribute(Health) then
        if not Target:HasTag("State.Dead") and Target:GetCurrent(Health) > 0 then
            return "GE_CharacterBase_DecreaseHealth", "Data.Damage"
        end
    elseif Target:HasAttribute("UDemoAttributeSet.Health") and not Target:HasTag("Demo.State.Dead")
        and Target:GetCurrent("UDemoAttributeSet.Health") > 0 then
        return "GE_Demo_Damage", "Demo.Data.Damage"
    end
end

function Combat.BeginLife(Serial)
    -- 같은 등장 알림이 두 번 와도 진행 중인 예고·남은 체력 보존. 이미 끝난 생명 번호로 사체를 되살리는 요청은 거부
    if Combat.LifeId and Serial == Combat.LifeId then
        return Combat.State ~= "Dead"
    end
    if Serial ~= (Combat.LifeId or 0) + 1 or (Combat.LifeId and Combat.State ~= "Dead") then
        return false
    end

    -- 석관에 설정된 최대 체력으로 기존 GAS 효과 적용. 회복 실패 시 사망 태그와 이전 생명 번호를 유지해 다음 등장 요청에서 재시도
    local Max = ASC:GetBase(MaxHealth)
    if not ASC:ApplyEffectToSelf("GE_CharacterBase_Init", { ["Data.MaxHealth"] = Max }) or ASC:GetCurrent(Health) <= 0 then
        return false
    end
    if ASC:HasTag("State.Dead") then
        ASC:RemoveLooseTag("State.Dead")
    end
    -- GAS 태그 변경 콜백에서 다시 치명타가 들어와도 죽은 개체를 Ready로 덮어쓰지 않도록 최종 상태 확인
    if ASC:HasTag("State.Dead") or ASC:GetCurrent(Health) <= 0 then
        return false
    end
    if not Combat.LifeId and Combat.State == "Dead" then
        -- 첫 노출 전에 사망과 복구가 같은 프레임이면 브레인이 사망을 관찰하지 못할 수 있어 최초 상승을 막는 표시 해제
        Mesh:SetAnimGraphBool("Dead", false)
    end
    -- 새 생명에 이전 휘두름의 타격권·대기 시간 인계 방지. 캡슐 복원과 BT 재개 시점은 상승 모션을 확인하는 브레인 소관
    Combat.LifeId, Combat.State, TargetId, Cooldown = Serial, "Ready", nil, 1.0
    return true
end

function Combat.TryAttack(Pawn)
    if Combat.State ~= "Ready" or Cooldown > 0 or not InArc(Pawn, StartRange, StartDot) then return end
    if not DamageEffect(Pawn) then return end
    -- 예고를 시작한 Pawn의 UUID 저장. 타격 전에 빙의가 바뀌면 새 Pawn에 이전 휘두름이 맞는 현상 방지
    -- 경로의 대기 입력·속도 해제. 추적 Lua는 Windup 동안 선회를 건너뛰어 플레이어가 본 공격 방향 유지
    Combat.State, TargetId = "Windup", Pawn.UUID
    Path:CancelPathMove(true)
    Mesh:RestartAnimGraphPlayer("Wraith Attack")
    Mesh:SetAnimGraphBool("Attacking", true)
end

function Combat.CancelSwing()
    if Combat.State == "Windup" then
        -- BT 중단·표적 교체는 첫 그래프 평가 전에도 발생 가능. 대기 중인 타격권 폐기 후 1초간 다음 예고 유예
        Combat.State, TargetId, Cooldown = "Ready", nil, 1.0
        Mesh:SetAnimGraphBool("Attacking", false)
    end
end

local function Die()
    -- 사망 태그와 체력은 GAS가 Event.Death를 보내기 전에 확정. 이전 생명의 늦은 통지와 같은 사망의 중복 전달 차단
    if Combat.State == "Dead" or not ASC:HasTag("State.Dead") or ASC:GetCurrent(Health) > 0 then return end
    -- 먼저 Dead로 전환해 이미 대기열에 들어온 타격 알림 차단. 사망 클립 재생 중에도 통행할 수 있도록 캡슐 즉시 해제
    Combat.State, TargetId = "Dead", nil
    Path:CancelPathMove(true)
    Capsule:SetCollisionEnabled(CollisionEnabled.NoCollision)
    Mesh:SetAnimGraphBool("Attacking", false)
    Mesh:SetAnimGraphBool("HitReacting", false)
    -- 재대여한 액터의 이전 사망 클립 완료 표시 해제. 이번 사체가 쓰러지기 전에 풀에 반환되는 현상 방지
    Mesh:RestartAnimGraphPlayer("Wraith Death")
    Mesh:SetAnimGraphBool("Dead", true)

    -- 필드는 UUID로 석관을 찾고 생명 번호로 현재 등장분인지 확인. 첫 노출 전 사망은 전투 상태만 정리
    local Encounter = World.OssuaryEncounter
    if Encounter and Combat.LifeId then
        Encounter.RecordDeath(Id, Combat.LifeId)
    end
end

local function OnHealthChanged(Old, New)
    -- 막타 포함 받은 피해를 HUD 피해 숫자로 표시
    if New < Old and World.ShowCombatDamage then World.ShowCombatDamage(Actor, Old - New, "Enemy", 0.9) end
    if New >= Old or New <= 0 or not Combat.LifeId or Combat.State == "Dead" then return end
    if World.SetCombatHUDTarget then
        World.SetCombatHUDTarget(Actor, "납골당 망령")
    end
    -- 등장 중에는 경직 생략. 체력이 0인 치명타는 GAS의 Event.Death에서 처리
    if not Mesh:IsAnimGraphPlayerFinished("Wraith Rise") then return end
    -- 피격이 이전 공격의 표적 예약을 취소하므로, 남아 있는 타격 알림만으로 공격을 재개할 수 없는 상태
    Combat.State, TargetId = "Hit", nil
    Path:CancelPathMove(true)
    Mesh:SetAnimGraphBool("Attacking", false)
    Mesh:RestartAnimGraphPlayer("Wraith Hit")
    Mesh:SetAnimGraphBool("HitReacting", true)
end

function BeginPlay()
    -- 같은 필드의 권속이 공유할 두 음원을 첫 교전 전에 준비. 풀 재등장과 공격 알림은 메모리의 PCM 재사용
    Audio.PreloadSound(ArmFoldSound)
    Audio.PreloadSound(BladeSwingSound)
    Id, ASC = Actor.UUID, Actor:GetAbilitySystem()
    Mesh, Capsule = Actor:GetSkeletalMeshComponent(), Actor:GetComponentByClass("UCapsuleComponent")
    Path = Actor:GetComponentByClass("UPathFollowingComponent")
    World.OssuaryCombat = World.OssuaryCombat or {}
    local Previous = World.OssuaryCombat[Id]
    -- 스크립트 교체는 같은 생명의 연속. 생명 번호와 전투 상태를 함께 복원해 재등장 중복 처리와 이미 소비된 타격권 재발급 방지
    if Previous then
        Combat.LifeId = Previous.LifeId
        Combat.State, TargetId, Cooldown = Previous.State, Previous.TargetId, Previous.Cooldown
    else
        Cooldown = 1.0
    end
    World.OssuaryCombat[Id] = Combat
    -- 최대 체력이 0인 첫 시작에만 40으로 초기화. 스크립트 교체 시 살아 있는 망령의 남은 체력과 사망 태그 보존
    if ASC:GetBase(MaxHealth) == 0 then
        ASC:ApplyEffectToSelf("GE_CharacterBase_Init", { ["Data.MaxHealth"] = 40 })
    end
    if not ASC:HasTag("Character.Monster") then ASC:AddLooseTag("Character.Monster") end
    ASC:OnAttributeChanged(Health, OnHealthChanged)
    ASC:OnGameplayEvent("Event.Death", Die)
    -- 구형 전투 Lua가 번호 없이 통보한 사망은 교체 시 한 번 보충. 이미 반영했다면 필드가 중복 제외
    if ASC:HasTag("State.Dead") then
        if Previous and not Previous.BeginLife and Combat.State == "Dead" and Combat.LifeId and World.OssuaryEncounter then
            World.OssuaryEncounter.RecordDeath(Id, Combat.LifeId)
        else
            Die()
        end
    end
end

function OnAnimNotify(Name)
    -- 피격·사망·BT 중단으로 취소된 공격은 큐에 남아 있던 소리와 타격 알림을 함께 폐기
    if Combat.State ~= "Windup" then
        return
    end
    -- 팔을 접는 예고와 검을 내뻗는 소리는 모션에 귀속. 헛스윙에서도 각 시점에 한 번 재생
    -- 팔을 접는 벌레음은 낮게, 이어지는 칼날음은 더 선명하게 들리도록 조정한 재생 볼륨
    if Name == "KindredArmFold" then
        Audio.PlaySound(ArmFoldSound, 0.63375)
        return
    elseif Name == "KindredBladeSwing" then
        Audio.PlaySound(BladeSwingSound, 0.7625)
        return
    elseif Name ~= "WraithMeleeHit" then
        return
    end
    -- 한 휘두름에 타격권 하나. 거리 검사와 GAS 호출보다 먼저 Recover로 전환해 빗나감·중복 알림·동기 콜백 모두에서 재타격 차단
    local LockedTarget = TargetId
    Combat.State, TargetId = "Recover", nil
    Mesh:SetAnimGraphBool("Attacking", false)
    local Pawn = World.GetPlayerPawn()
    -- 예고 때 잠근 Pawn이 타격 순간에도 사거리와 정면 범위 안에 있어야 적중. 예고 후 회피한 경우 피해 없이 회복 진행
    if not Pawn or Pawn.UUID ~= LockedTarget or not InArc(Pawn, HitRange, HitDot) then return end
    local Effect, Key = DamageEffect(Pawn)
    -- 헌터의 회피·패링은 이 피해 효과를 받을 때 GAS가 판정. 실제 체력이 줄어든 경우에만 피격 반응 발생
    if Effect then ASC:ApplyEffectToTarget(Pawn, Effect, { [Key] = Damage }) end
end

function Tick(DeltaTime)
    -- 경직·공격 클립 종료 시점부터 0.75초 재공격 대기. Ready 동안만 시간을 차감해 모션 재생 시간과 분리
    if Combat.State == "Ready" then
        Cooldown = math.max(0, Cooldown - DeltaTime)
    elseif Combat.State == "Hit" and Mesh:IsAnimGraphPlayerFinished("Wraith Hit") then
        Mesh:SetAnimGraphBool("HitReacting", false)
        Combat.State, Cooldown = "Ready", Rest
    elseif (Combat.State == "Windup" or Combat.State == "Recover") and Mesh:IsAnimGraphPlayerFinished("Wraith Attack") then
        -- 타격 알림을 받지 못한 공격도 클립이 끝나면 표적 해제. 별도 타이머로 피해를 보충하지 않고 다음 공격 허용
        Mesh:SetAnimGraphBool("Attacking", false)
        Combat.State, TargetId, Cooldown = "Ready", nil, Rest
    end
end

function EndPlay(Reloading)
    if Reloading then
        -- 같은 월드의 새 인스턴스가 표적과 남은 대기 시간을 복원할 수 있도록 기존 전투 표에 기록
        Combat.TargetId, Combat.Cooldown = TargetId, Cooldown
        return
    end
    -- 실제 종료 시 월드 참조 반납. GAS 구독은 Lua 런타임이 함께 해제
    if Id then World.OssuaryCombat[Id] = nil end
    if Mesh and Mesh:IsValid() then
        Mesh:SetAnimGraphBool("Attacking", false)
        Mesh:SetAnimGraphBool("HitReacting", false)
    end
end
