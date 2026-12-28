# Volt Lang Game — Language Specification 0.2

**Status:** syntax specification; compiler/runtime implementation is pending. This specification adds the Game section to Volt Lang. It does not replace Volt Lang Basic, Volt Lang AI or Volt Lang Hardware.

## 1. Compatibility contract

Volt Lang Game is part of Volt Lang, not a separate language.

- Source files use `.xl`; compiled executables use `.exl`.
- Game projects use the existing Volt project/compiler identity and shared Basic-language conventions.
- Existing Basic, AI and Hardware syntax must remain unchanged.
- The Game section supports 2D, 2.5D and 3D through one scene, resource and scripting model.
- Statements use semicolons. Blocks use braces. Names are case-sensitive.
- The syntax below is normative for the Game section. Engine behavior is only implemented when a runtime/backend explicitly supports it.

## 2. Project declaration

A Game project declares metadata, render mode, window settings and its startup scene.

```volt
module Games.ShadowRPG;

import Volt.Game;

game ShadowRPG {
    title: "ShadowRPG";
    mode: GameMode.ThreeD;

    window: GameWindow {
        width: 1280;
        height: 720;
        resizable: true;
        fullscreen: false;
        verticalSync: true;
    }

    startScene: "MainWorld";
}
```

Exactly one top-level `game` declaration is allowed in a Game entry module. `mode` is one of `GameMode.TwoD`, `GameMode.TwoPointFiveD` or `GameMode.ThreeD`.

## 3. Core type and value conventions

Game declarations reuse Volt Basic types and expressions. The Game API adds these value types:

| Type | Meaning |
|---|---|
| `Vector2` | two-dimensional position, direction or scale |
| `Vector3` | three-dimensional position, direction or scale |
| `Color` | RGBA color |
| `Transform2D` | 2D transform |
| `Transform3D` | 3D transform |
| `Node` | base scene node reference |
| `Resource` | loaded or loadable asset |
| `Scene` | instantiable scene resource |

Constructors are `vector2(x, y)`, `vector3(x, y, z)` and `color(r, g, b, a)`. Numeric literals follow Volt Basic numeric typing and conversion rules.

## 4. Scene and node tree

A scene is a named, reusable tree. Each node has a unique name within its parent, a declared node type, optional properties and zero or more child nodes.

```volt
scene MainWorld {
    node World: Node3D {
        node Player: Character3D {
            position: vector3(0.0, 1.0, 0.0);
        }

        node SpawnPoint: Marker3D {
            position: vector3(8.0, 0.0, 4.0);
        }
    }
}
```

Rules:

1. A scene has one implicit root unless an explicit root node is declared.
2. Node names must be unique among siblings.
3. Child nodes are nested inside their parent declaration.
4. Node properties must be valid for that node type.
5. The selected game mode is checked by the semantic checker; incompatible node types are errors, not silently converted.
6. Node paths are resolved from the scene root. A missing path is a compile/build diagnostic.

## 5. Rendering modes

### 5.1 2D mode

```volt
game PixelQuest {
    title: "PixelQuest";
    mode: GameMode.TwoD;
    startScene: "Main";
}

scene Main {
    node Camera: Camera2D {
        projection: Projection2D.Orthographic;
    }

    node Hero: Sprite2D {
        texture: asset("assets/hero.png");
        position: vector2(120.0, 80.0);
        scale: vector2(1.0, 1.0);
        rotation: 0.0;
    }

    node Ground: TileMap2D {
        tileSet: asset("assets/ground.tiles");
    }
}
```

2D node family: `Node2D`, `Sprite2D`, `AnimatedSprite2D`, `TileMap2D`, `Camera2D`, `Area2D`, `RigidBody2D`, `CharacterBody2D`, `CollisionShape2D`, `Marker2D` and `ParticleEmitter2D`.

2D transforms use `Vector2`. The renderer draws in 2D coordinates. Depth/layer ordering is explicit through the node's `zIndex` property where supported.

### 5.2 2.5D mode

```volt
game AncientCity {
    title: "Ancient City";
    mode: GameMode.TwoPointFiveD;
    startScene: "City";
}

scene City {
    node Camera: Camera2D {
        projection: Projection2D.Isometric;
        depthSort: DepthSort.YAxis;
    }

    node Ground: TileMap2D {
        tileSet: asset("assets/city.tiles");
        projection: TileProjection.Isometric;
    }

    node Guardian: Billboard3D {
        texture: asset("assets/guardian.png");
        position: vector3(4.0, 0.0, 7.0);
        faceCamera: true;
    }
}
```

2.5D combines a 2D presentation/projection with depth-aware placement. Supported concepts include isometric and oblique projection, depth sorting, layered sprites, billboard sprites, 3D coordinates and optional 3D collision. A project must declare `GameMode.TwoPointFiveD`; 2.5D is not inferred from camera angle.

### 5.3 3D mode

```volt
game ShadowRPG {
    title: "ShadowRPG";
    mode: GameMode.ThreeD;
    startScene: "MainWorld";
}

scene MainWorld {
    node Camera: Camera3D {
        projection: Projection3D.Perspective;
        fieldOfView: 70.0;
        nearClip: 0.1;
        farClip: 1000.0;
    }

    node Player: Character3D {
        model: asset("assets/player.vmodel");
        position: vector3(0.0, 1.0, 0.0);

        collision: CapsuleShape3D {
            radius: 0.45;
            height: 1.8;
        }
    }

    node Sun: DirectionalLight3D {
        intensity: 1.0;
        shadows: true;
    }

    node Terrain: MeshInstance3D {
        mesh: asset("assets/terrain.vmesh");
    }
}
```

3D node family: `Node3D`, `MeshInstance3D`, `Character3D`, `RigidBody3D`, `StaticBody3D`, `Area3D`, `CollisionShape3D`, `Camera3D`, `DirectionalLight3D`, `PointLight3D`, `SpotLight3D`, `Marker3D` and `ParticleEmitter3D`.

## 6. Scripts and lifecycle

A script attaches behavior to a node or reusable game object. It uses Volt Basic declarations and control flow.

```volt
script PlayerController {
    variable speed: f32 = 5.0;

    on ready() {
        Console.write("Player ready");
    }

    on update(delta: f32) {
        variable axis: f32 = Input.axis("MoveLeft", "MoveRight");
        transform.translate(vector3(axis * speed * delta, 0.0, 0.0));
    }

    on physicsUpdate(delta: f32) {
        // Fixed-step movement and physics interaction.
    }

    on removed() {
        // Release resources owned by this script.
    }
}
```

Defined lifecycle identifiers:

- `ready()`: called once after the node enters the active scene.
- `update(delta: f32)`: frame update.
- `physicsUpdate(delta: f32)`: fixed-step physics update.
- `draw()`: custom 2D drawing callback; valid only for compatible 2D scripts.
- `removed()`: called when the node leaves the active scene.

The runtime must define callback ordering, delta-time units, threading and exception/error behavior. A compiler must reject duplicate lifecycle declarations in one script.

## 7. Input actions

```volt
input MoveForward: InputAction {
    keys: [Key.W, Key.Up];
    deadZone: 0.15;
}

input Jump: InputAction {
    keys: [Key.Space];
}

script PlayerInput {
    on update(delta: f32) {
        when Input.justPressed("Jump") {
            Player.jump();
        }

        variable move: f32 = Input.axis("MoveLeft", "MoveRight");
        Player.move(move * 5.0 * delta);
    }
}
```

Input actions are device-independent. The platform layer maps keyboard, controller, touch and other supported devices to action names. Unsupported device capabilities must produce a diagnostic or runtime capability result, never a silent success.

## 8. Physics and collision

```volt
component Body: RigidBody3D {
    mass: 1.0;
    gravity: true;
    friction: 0.6;
}

component Hitbox: CollisionShape3D {
    shape: BoxShape3D {
        size: vector3(1.0, 1.0, 1.0);
    }
}

script DamageHandler {
    on collision(other: Node) {
        when other.hasTag("Enemy") {
            Health.damage(10);
        }
    }
}
```

The physics API must distinguish 2D and 3D body/shape types. The engine contract must specify fixed-step frequency, collision layers/masks, continuous collision detection, determinism guarantees and backend limitations.

## 9. Animation, audio and materials

```volt
animation Walk {
    source: asset("assets/player.vanim");
    loop: true;
    speed: 1.0;
}

audio Footstep {
    source: asset("assets/footstep.ogg");
    spatial: true;
    volume: 0.8;
}

material Stone {
    shader: Shader.Standard;
    albedo: color(0.35, 0.38, 0.42, 1.0);
    roughness: 0.9;
    metallic: 0.0;
}
```

The resource pipeline must define path resolution relative to the project root, import settings, resource lifetime, asynchronous loading, cache behavior and actionable failure diagnostics. Asset extensions shown here are logical Volt resource formats; importers may accept other source formats.

## 10. Game API surface

The initial standard module is `Volt.Game`. Its API families are:

- `Scene`, `Node`, `Node2D`, `Node3D`: scene-tree access and node lifecycle.
- `Transform2D`, `Transform3D`, `Vector2`, `Vector3`: transforms and math.
- `Input`: action state and axis values.
- `Physics2D`, `Physics3D`: queries, bodies and collision.
- `Animation`: animation playback and state.
- `Audio`: audio playback and spatial emitters.
- `Resource`, `asset(path)`: resource references and loading.
- `Time`: frame delta and monotonic game time.
- `Console`: development logging and diagnostics.

The API is platform-neutral. A backend must advertise supported renderers, physics features, audio capabilities and target platforms. Syntax availability alone does not guarantee hardware support.

## 11. Grammar outline

The following EBNF describes the structural Game declarations. Expressions, types, annotations and ordinary statements are delegated to the Volt Basic grammar.

```ebnf
game-declaration = "game", identifier, "{",
                   game-property, { game-property }, "}" ;

game-property   = "title", ":", string, ";"
                | "mode", ":", game-mode, ";"
                | "window", ":", "GameWindow", "{",
                  window-property, { window-property }, "}", 
                | "startScene", ":", string, ";" ;

game-mode       = "GameMode.TwoD"
                | "GameMode.TwoPointFiveD"
                | "GameMode.ThreeD" ;

scene-declaration = "scene", identifier, "{",
                    node-declaration, { node-declaration }, "}" ;

node-declaration  = "node", identifier, ":", type-name, "{",
                    { property-declaration | node-declaration }, "}" ;

script-declaration = "script", identifier, "{",
                     { variable-declaration
                     | lifecycle-declaration
                     | function-declaration }, "}" ;

lifecycle-declaration = "on", lifecycle-name, "(", [ parameters ], ")",
                        block ;
```

This outline is intentionally additive: it does not redefine Volt Basic expressions or function syntax.

## 12. Semantic validation requirements

The Game checker must at minimum validate:

1. Exactly one Game declaration per entry module and a valid mode.
2. A declared startup scene exists.
3. Scene and sibling node names are unique.
4. Node types and properties are valid for the selected mode.
5. 2D-only and 3D-only resources are not assigned across incompatible types.
6. Property values match their declared types.
7. Referenced scripts, assets, scenes and input actions resolve.
8. Lifecycle callback names and signatures are valid.
9. Physics body and collision shape dimensions/types match the selected dimension.
10. Unsupported target/backend capabilities are reported explicitly.

Diagnostics should include source file, line/column, error code and a concise correction hint.

## 13. CLI contract

Proposed commands:

```sh
volt game check
volt game build --mode 2d
volt game build --mode 2.5d
volt game build --mode 3d
volt game run
```

These commands are part of the intended interface; they must not be advertised as available until implemented. Game build output must report target platform, renderer/backend, asset-import failures and unsupported features. The resulting executable uses the Volt `.exl` contract.

## 14. Implementation boundary

This document specifies syntax and required behavior. An initial standalone Game parser/validator and the `volt game check` CLI command now exist. They recognize the top-level Game/scene/node structure and named Game declaration blocks, and validate the project mode, startup scene, duplicate scene/sibling names and basic 2D-versus-3D node compatibility. This is an early structural parser, not yet the complete shared Volt AST or a game execution engine.

Implementation must preserve the existing Volt compiler, lexer/parser, supported Basic subset, tests and RV64 backend. Additive work remains:

1. Lexer/parser support and AST nodes for Game declarations.
2. Parser/conformance tests for project, scene, node, script, input, physics, animation, audio and material syntax.
3. Semantic checks listed above.
4. Platform-neutral scene representation and asset import pipeline.
5. 2D scene runtime and renderer.
6. 2.5D projection/depth pipeline.
7. 3D scene runtime and renderer.
8. Input, physics, animation, audio and end-to-end build tests.

No mode is considered implemented until a representative project parses, passes semantic checks, builds and runs in an automated end-to-end test.
