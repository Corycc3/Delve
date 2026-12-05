"""Include-what-you-use audit, in the spirit of Unreal's IWYU build rules.

Unreal builds with include-what-you-use: each file has to include (or, for a header, forward-declare) what
it uses. The stand-in engine is one big header that declares everything, so the logic tests can't see a file
that only compiles because the stand-in is so generous. Checks:

  1. Self-contained headers: every game header compiles on its own (the stand-in supplies the engine).
  2. Game names: a use of a game type (ADungeonRoom...) or a qualified name (Dungeon::DoorWidth,
     EDelveModel::Bow...) must be reachable through the file's includes, followed through the game's headers.
  3. Engine names: a use of one of the engine types in ENGINE must be reachable the same way, through the
     engine headers the game includes (and the few engine-to-engine includes in IMPLIES). A header may
     forward-declare the class instead (including the inline 'TObjectPtr<class UFoo>' form).

--strict asks for more: a direct include of every declaring header (a .cpp may still rely on its own
header's includes). That is stricter than Unreal needs, so it's a tidy-up report, not a build risk.

Known limits: names reached through 'using namespace' (unqualified) aren't seen, a .cpp that only passes a
pointer around may still be told to include the type's header, and the ENGINE and IMPLIES tables are
hand-written from Unreal 5.5's layout. They cover the engine types this game uses, not the whole engine, and
they leave out engine-to-engine includes that aren't certain, so a report may be one Unreal's own includes
would already cover. Unreal's shared precompiled header would also hide many of these in a normal build;
they matter when it's off (non-unity or adaptive builds of a changed file can still use it, but not always).

tests.cpp is checked too, but its findings are listed for information only (it's not part of the game build).

Usage:  python3 Tools/Audits/iwyu.py [--strict]        exit code 0 = clean (tests.cpp excepted), 1 = findings
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

# Engine type -> headers that declare it (any one will do).
ENGINE = {
    "UWorld": ["Engine/World.h"],
    "AActor": ["GameFramework/Actor.h"],
    "APawn": ["GameFramework/Pawn.h"],
    "ACharacter": ["GameFramework/Character.h"],
    "APlayerController": ["GameFramework/PlayerController.h"],
    "AGameModeBase": ["GameFramework/GameModeBase.h"],
    "AHUD": ["GameFramework/HUD.h"],
    "AAIController": ["AIController.h"],
    "USaveGame": ["GameFramework/SaveGame.h"],
    "UGameUserSettings": ["GameFramework/GameUserSettings.h"],
    "USceneComponent": ["Components/SceneComponent.h"],
    "UStaticMeshComponent": ["Components/StaticMeshComponent.h"],
    "UInstancedStaticMeshComponent": ["Components/InstancedStaticMeshComponent.h"],
    "UProceduralMeshComponent": ["ProceduralMeshComponent.h"],
    "UPointLightComponent": ["Components/PointLightComponent.h"],
    "UDirectionalLightComponent": ["Components/DirectionalLightComponent.h"],
    "USkyLightComponent": ["Components/SkyLightComponent.h"],
    "USkyAtmosphereComponent": ["Components/SkyAtmosphereComponent.h"],
    "UExponentialHeightFogComponent": ["Components/ExponentialHeightFogComponent.h"],
    "UCapsuleComponent": ["Components/CapsuleComponent.h"],
    "UBoxComponent": ["Components/BoxComponent.h"],
    "USphereComponent": ["Components/SphereComponent.h"],
    "UAudioComponent": ["Components/AudioComponent.h"],
    "UCameraComponent": ["Camera/CameraComponent.h"],
    "USpringArmComponent": ["GameFramework/SpringArmComponent.h"],
    "UCharacterMovementComponent": ["GameFramework/CharacterMovementComponent.h"],
    "UProjectileMovementComponent": ["GameFramework/ProjectileMovementComponent.h"],
    "UStaticMesh": ["Engine/StaticMesh.h"],
    "UTexture2D": ["Engine/Texture2D.h"],
    "UMaterialInterface": ["Materials/MaterialInterface.h", "Materials/MaterialInstanceDynamic.h"],
    "UMaterialInstanceDynamic": ["Materials/MaterialInstanceDynamic.h"],
    "UCollisionProfile": ["Engine/CollisionProfile.h"],
    "FHitResult": ["Engine/HitResult.h", "Engine/EngineTypes.h"],
    "FTimerHandle": ["TimerManager.h", "Engine/TimerHandle.h", "Engine/EngineTypes.h"],
    "FTimerManager": ["TimerManager.h"],
    "UGameplayStatics": ["Kismet/GameplayStatics.h"],
    "UKismetSystemLibrary": ["Kismet/KismetSystemLibrary.h"],
    "TActorIterator": ["EngineUtils.h"],
    "TObjectIterator": ["UObject/UObjectIterator.h"],
    "ConstructorHelpers": ["UObject/ConstructorHelpers.h"],
    "FRotationMatrix": ["Math/RotationMatrix.h"],
    "AsyncTask": ["Async/Async.h"],
    "USoundWaveProcedural": ["Sound/SoundWaveProcedural.h"],
    "USoundAttenuation": ["Sound/SoundAttenuation.h"],
    "UReverbEffect": ["Sound/ReverbEffect.h"],
    "UCanvas": ["Engine/Canvas.h"],
    "UFont": ["Engine/Font.h"],
    "FCanvasTileItem": ["CanvasItem.h"],
    "FCanvasTextItem": ["CanvasItem.h"],
    "FCanvasTriangleItem": ["CanvasItem.h"],
    "FCanvasLineItem": ["CanvasItem.h"],
    "GEngine": ["Engine/Engine.h"],
    "ASkyLight": ["Engine/SkyLight.h"],
    "ADirectionalLight": ["Engine/DirectionalLight.h"],
    "APostProcessVolume": ["Engine/PostProcessVolume.h"],
    "AExponentialHeightFog": ["Engine/ExponentialHeightFog.h"],
    "IConsoleManager": ["HAL/IConsoleManager.h"],
    "FAutoConsoleCommand": ["HAL/IConsoleManager.h"],
    "FAutoConsoleCommandWithWorldAndArgs": ["HAL/IConsoleManager.h"],
    "FPlatformTime": ["HAL/PlatformTime.h"],
    "FModuleManager": ["Modules/ModuleManager.h"],
    "Algo": ["Algo/Reverse.h"],
    "DrawDebugLine": ["DrawDebugHelpers.h"],
    "DrawDebugBox": ["DrawDebugHelpers.h"],
    "DrawDebugSphere": ["DrawDebugHelpers.h"],
    "FKey": ["InputCoreTypes.h"],
    "EKeys": ["InputCoreTypes.h"],
}

# Engine header -> engine headers it is known to include (only certain ones).
IMPLIES = {
    "GameFramework/Actor.h": ["Components/SceneComponent.h"],
    "GameFramework/Pawn.h": ["GameFramework/Actor.h"],
    "GameFramework/Character.h": ["GameFramework/Pawn.h"],
    "GameFramework/Controller.h": ["GameFramework/Actor.h"],
    "GameFramework/PlayerController.h": ["GameFramework/Controller.h"],
    "AIController.h": ["GameFramework/Controller.h"],
    "GameFramework/Info.h": ["GameFramework/Actor.h"],
    "GameFramework/GameModeBase.h": ["GameFramework/Info.h"],
    "GameFramework/HUD.h": ["GameFramework/Actor.h"],
    "Engine/SkyLight.h": ["GameFramework/Info.h"],
    "Engine/ExponentialHeightFog.h": ["GameFramework/Info.h"],
    "Engine/DirectionalLight.h": ["GameFramework/Actor.h"],
    "Engine/PostProcessVolume.h": ["GameFramework/Actor.h"],
    "Components/PrimitiveComponent.h": ["Components/SceneComponent.h"],
    "Components/MeshComponent.h": ["Components/PrimitiveComponent.h"],
    "Components/StaticMeshComponent.h": ["Components/MeshComponent.h"],
    "Components/InstancedStaticMeshComponent.h": ["Components/StaticMeshComponent.h"],
    "ProceduralMeshComponent.h": ["Components/MeshComponent.h"],
    "Components/ShapeComponent.h": ["Components/PrimitiveComponent.h"],
    "Components/CapsuleComponent.h": ["Components/ShapeComponent.h"],
    "Components/BoxComponent.h": ["Components/ShapeComponent.h"],
    "Components/SphereComponent.h": ["Components/ShapeComponent.h"],
    "Components/LightComponentBase.h": ["Components/SceneComponent.h"],
    "Components/LightComponent.h": ["Components/LightComponentBase.h"],
    "Components/LocalLightComponent.h": ["Components/LightComponent.h"],
    "Components/PointLightComponent.h": ["Components/LocalLightComponent.h"],
    "Components/DirectionalLightComponent.h": ["Components/LightComponent.h"],
    "Components/SkyLightComponent.h": ["Components/LightComponentBase.h"],
    "Components/AudioComponent.h": ["Components/SceneComponent.h"],
    "Camera/CameraComponent.h": ["Components/SceneComponent.h"],
    "GameFramework/SpringArmComponent.h": ["Components/SceneComponent.h"],
    "Materials/MaterialInstance.h": ["Materials/MaterialInterface.h"],
    "Materials/MaterialInstanceDynamic.h": ["Materials/MaterialInstance.h"],
}

# Engine header -> classes it is known to forward-declare (only certain ones), which a header may then use
# as a pointer without its own declaration.
FORWARD = {
    "GameFramework/Actor.h": ["UWorld"],                         # AActor::GetWorld()
    "Components/PrimitiveComponent.h": ["UMaterialInstanceDynamic", "UMaterialInterface"],   # CreateDynamicMaterialInstance()
}

KEYWORDS = set("""alignas alignof and asm auto bool break case catch char class const constexpr consteval constinit
const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false float
for friend goto if inline int long mutable namespace new noexcept not nullptr operator or private protected public
register reinterpret_cast return short signed sizeof static static_assert static_cast struct switch template this
throw true try typedef typeid typename union unsigned using virtual void volatile while override final""".split())

def includes(text):
    return set(re.findall(r'^\s*#\s*include\s+"([^"]+)"', text, re.M))

def forward_decls(text):
    """Forward declarations, including the elaborated 'TObjectPtr<class UFoo>' form."""
    return set(re.findall(r"^\s*(?:class|struct)\s+(\w+)\s*;", text, re.M)) | \
        set(re.findall(r"[<(,]\s*(?:const\s+)?(?:class|struct)\s+(\w+)\s*[*&>]", text))

def header_decls(text):
    """Returns (global_types, {namespace: set(names)}) declared in a header (comments/strings already blanked)."""
    gtypes, ns_names = set(), {}
    stack, stmt, i, n = [], [], 0, len(text)   # stack entries: ("ns", name) | ("enum", ns) | ("block", None)
    def ns_now():
        names = [e[1] for e in stack if e[0] == "ns"]
        return "::".join(names) if names and all(e[0] == "ns" for e in stack) else None
    def declare(head, opening):
        head = " ".join(head.split())
        head = re.sub(r"^\s*#.*$", "", head)
        if not head:
            return
        head = re.sub(r"\btemplate\s*<[^{;]*?>\s*", "", head)
        m = re.match(r"(?:\w+\s+)*?(class|struct|union|enum\s+class|enum\s+struct|enum)\s+(?:DELVE_API\s+)?(\w+)(?:\s*:\s*[\w:\s,<>]+)?$", head)
        where = ns_now()
        if m and opening:
            name = m.group(2)
            if where == "":
                gtypes.add(name)
            elif where:
                ns_names.setdefault(where, set()).add(name)
            return
        if where is None or re.match(r"(using\s+namespace|namespace|friend|static_assert|return)\b", head):
            return
        m = re.match(r"using\s+(\w+)\s*=", head) or re.match(r"typedef\b.*?\b(\w+)\s*$", head)
        if not m:
            eq, par = head.find("="), head.find("(")
            if eq >= 0 and (par < 0 or eq < par):
                m = re.search(r"(\w+)\s*(?:\[[^\]]*\])?\s*=", head)
            else:
                m = re.search(r"(?:operator\s*\S+|(\w+))\s*\(", head)
                if m and m.group(1) is None:
                    return
                if not m:
                    m = re.search(r"(\w+)\s*(?:\[[^\]]*\])?\s*$", head)
        if m and m.group(1) and m.group(1) not in KEYWORDS:
            if where == "":
                gtypes.add(m.group(1)) if head.startswith(("using", "typedef")) else None
            else:
                ns_names.setdefault(where, set()).add(m.group(1))
    while i < n:
        c = text[i]
        if c == "#":                         # preprocessor line
            j = text.find("\n", i); j = n if j < 0 else j
            i = j; continue
        if c == "{":
            head = "".join(stmt); stmt = []
            hs = " ".join(head.split())
            m = re.match(r"(?:inline\s+)?namespace\s+(\w+(?:::\w+)*)?$", hs)
            if m and (not stack or all(e[0] == "ns" for e in stack)):
                for part in (m.group(1) or "{anon}").split("::"):
                    stack.append(("ns", part))
                stack[-1] = stack[-1] + (len((m.group(1) or "x").split("::")),)
            elif re.search(r"\benum\s+(?!class|struct)(\w+)?\s*(:\s*\w+)?$", hs) and ns_now() is not None:
                declare(head, True)
                stack.append(("enum", ns_now()))
            else:
                declare(head, True)
                stack.append(("block", None))
            i += 1; continue
        if c == "}":
            if stack:
                top = stack.pop()
                if top[0] == "enum":
                    body_names = re.findall(r"(?:^|,)\s*(\w+)", "".join(stmt))
                    for nm in body_names:
                        if top[1]:
                            ns_names.setdefault(top[1], set()).add(nm)
                if top[0] == "ns" and len(top) == 3:
                    for _ in range(top[2] - 1):
                        stack.pop()
            stmt = []
            i += 1; continue
        if c == ";" and (not stack or stack[-1][0] == "ns"):
            declare("".join(stmt), False); stmt = []
            i += 1; continue
        if c == ";":
            stmt = []
            i += 1; continue
        stmt.append(c); i += 1
    for k in list(ns_names):
        ns_names[k].discard("")
    return gtypes, ns_names

def main():
    gen, inc = common.prepare()
    os.makedirs(common.WORK, exist_ok=True)
    headers = common.sources("*.h")
    cpps = common.sources("*.cpp")
    findings, info = [], []

    # 1. Self-contained headers.
    jobs = []
    for h in headers:
        tu = os.path.join(common.WORK, "iwyu_" + os.path.basename(h) + ".cpp")
        open(tu, "w").write(f'#include "{os.path.basename(h)}"\n')
        jobs.append((h, [common.CXX, "-std=c++20", "-fsyntax-only", "-w", "-I", common.MOCK, "-I", inc, "-I", gen, tu]))
    for h, p in common.compile_many(jobs):
        if p.returncode != 0:
            first = next((l for l in p.stderr.splitlines() if "error" in l), p.stderr.strip()[:300])
            findings.append(f"{common.rel(h)}: doesn't compile on its own: {first.replace(gen + '/', '')}")

    # 2. Who declares what.
    raw = {p: open(p, encoding="utf-8").read() for p in headers + cpps + [os.path.join(common.TESTS, "tests.cpp")]}
    clean = {p: common.strip_comments_and_strings(t) for p, t in raw.items()}
    type_home, ns_home, ns_seen = {}, {}, {}
    for h in headers:
        b = os.path.basename(h)
        gtypes, ns_names = header_decls(clean[h])
        for t in gtypes:
            type_home.setdefault(t, set()).add(b)
        for ns, names in ns_names.items():
            if "{anon}" in ns:
                continue
            ns_seen.setdefault(ns, set()).add(b)
            for nm in names:
                ns_home.setdefault((ns, nm), set()).add(b)
            # an enum's or struct's members used as Ns::Type::X go through the type
    for t in list(type_home):
        if t in ENGINE:
            del type_home[t]

    # 3. Check every file.
    strict = "--strict" in sys.argv
    game_inc = {os.path.basename(h): includes(raw[h]) for h in headers}
    def closure(start):
        """Every header reachable from these includes: game headers followed, engine headers via IMPLIES."""
        seen, todo = set(), list(start)
        while todo:
            h = todo.pop()
            if h in seen:
                continue
            seen.add(h)
            todo += list(game_inc.get(h, ())) + IMPLIES.get(h, [])
        return seen
    for path, text in clean.items():
        base = os.path.basename(path)
        is_header = path.endswith(".h")
        direct = includes(raw[path]) | {base}
        pair = os.path.join(common.SRC, base[:-4] + ".h") if base.endswith(".cpp") else None
        if pair and pair in raw:
            direct |= includes(raw[pair]) | {os.path.basename(pair)}
        avail = direct if strict else closure(direct)
        fwd = set()
        if is_header:
            # Its own forward declarations, and those of every header it reaches (strict: its own only).
            fwd = forward_decls(text)
            if not strict:
                for h in closure(direct):
                    hp = os.path.join(common.SRC, h)
                    if hp in clean:
                        fwd |= forward_decls(clean[hp])
                    fwd |= set(FORWARD.get(h, []))
        local_types = set(header_decls(text)[0]) if not is_header else set()
        missing = {}
        def need(name, homes, line):
            if set(homes) & avail or name in fwd or name in local_types:
                return
            missing.setdefault((name, tuple(sorted(homes))), line)
        for ln, line in enumerate(text.split("\n"), 1):
            if line.lstrip().startswith("#"):
                continue
            for a_, b_ in re.findall(r"\b(\w+)::(\w+)", line):
                if (a_, b_) in ns_home:
                    need(f"{a_}::{b_}", ns_home[(a_, b_)], ln)
                elif a_ in ns_seen and len(ns_seen[a_]) == 1 and a_ not in ENGINE:
                    need(f"{a_}::{b_}", ns_seen[a_], ln)
            for tok in re.findall(r"\b([A-Z]\w+)\b", line):
                if tok in type_home:
                    need(tok, type_home[tok], ln)
                elif tok in ENGINE:
                    need(tok, ENGINE[tok], ln)
        target = info if base == "tests.cpp" else findings
        for (name, homes), ln in sorted(missing.items(), key=lambda kv: kv[1]):
            target.append(f"{common.rel(path)}:{ln}: uses {name}, but {' or '.join(homes)} isn't {'included directly' if strict else 'reachable through its includes'}")

    for f in findings:
        print(f)
    if info:
        print(f"\ntests.cpp (information only, {len(info)}):")
        for f in info:
            print("  " + f)
    print(f"iwyu{' --strict' if strict else ''}: {len(headers)} headers, {len(cpps)} .cpp files, {len(findings)} findings")
    return 1 if findings else 0

if __name__ == "__main__":
    sys.exit(main())
