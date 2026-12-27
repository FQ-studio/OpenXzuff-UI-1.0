# Volt Lang Game — Syntax Draft 0.1

**Status:** additive language-design draft. This file defines the proposed Game section only. It does not replace or rewrite Volt Lang Basic, Volt Lang AI, or Volt Lang Hardware. The existing Xzuff Go compiler/frontend is the migration base and must be retained.

## 1. Design contract

Volt Lang Game adds game-oriented declarations and APIs while reusing the language's established conventions:

- `module`, `import`, `constant`, `variable`, `function`, `returns`, `record`, `when`, `repeat`, `choose`, annotations and brace-delimited blocks.
- Statements end with semicolons.
- Types remain explicit where required by the Basic language.
- Game code is compiled by the Volt Lang toolchain; it is not a separate programming language.
- One Game API supports 2D, 2.5D and 3D projects.
- Engine declarations are proposals until the parser, semantic checker, runtime and renderer implement them.

The Game section must not change existing Basic, AI or Hardware syntax.

## 2. Game project declaration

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
    }

    startScene: "MainWorld";
}
```

A `game` declaration describes project metadata and startup configuration. It does not create a running game until the runtime and build pipeline support it.

## 3. Supported rendering modes

### 2D

```volt
game PixelQuest {
    mode: GameMode.TwoD;

    scene Main {
        camera MainCamera: Camera2D {
            projection: Projection2D.Orthographic;
        }

        node Hero: Sprite2D {
            texture: asset("assets/hero.png");
            position: vector2(120.0, 80.0);
            scale: vector2(1.0, 1.0);
        }
    }
}
```

2D API scope: sprites, texture regions, tilemaps, 2D transforms, animation, input, collision shapes, rigid bodies, cameras, particles and 2D audio positioning.

### 2.5D

```volt
game AncientCity {
    mode: GameMode.TwoPointFiveD;

    scene City {
        camera MainCamera: Camera2D {
            projection: Projection2D.Isometric;
            depthSort: DepthSort.YAxis;
        }

        node Ground: TileMap2D {
            tileSet: asset("assets/city.tiles");
            projection: TileProjection.Isometric;
        }

        node Guardian: Sprite3D {
            texture: asset("assets/guardian.png");
            position: vector3(4.0, 0.0, 7.0);
            depth: 7.0;
        }
    }
}
```

2.5D API scope: isometric/oblique projection, depth sorting, layered sprites, 2D gameplay on 3D coordinates, billboard sprites, 2.5D lighting and optional 3D collision.

### 3D

```volt
game ShadowRPG {
    mode: GameMode.ThreeD;

    scene MainWorld {
        camera MainCamera: Camera3D {
            projection: Projection3D.Perspective;
            fieldOfView: 70.0;
            nearClip: 0.1;
            farClip: 1000.0;
        }

        node Player: Character3D {
            model: asset("assets/player.vmodel");
            position: vector3(0.0, 1.0, 0.0);
            collision: CapsuleShape {
                radius: 0.45;
                height: 1.8;
            }
        }

        node Sun: DirectionalLight3D {
            intensity: 1.0;
            shadows: true;
        }
    }
}
```

3D API scope: meshes, materials, skeletons, animation, cameras, lights, shadows, terrain, physics bodies, collision shapes, particles, audio emitters and spatial transforms.

## 4. Shared scene and node model

All modes use the same scene tree model. Nodes have a stable name, a node type, optional parent-child relationships, transforms and attached components.

```volt
scene Main {
    node World: Node3D {
        node Player: Character3D {
            position: vector3(0.0, 0.0, 0.0);
        }

        node SpawnPoint: Marker3D {
            position: vector3(8.0, 0.0, 4.0);
        }
    }
}
```

The selected game mode determines which node types and rendering features are valid. A 2D scene must not silently accept a 3D-only node.

## 5. Entity lifecycle and game scripts

Game callbacks use named lifecycle blocks. Their exact scheduling and threading rules must be defined by the runtime.

```volt
script PlayerController {
    variable speed: f32 = 5.0;

    on ready() {
        Console.write("Player ready");
    }

    on update(delta: f32) {
        // Read input and update movement.
    }

    on physicsUpdate(delta: f32) {
        // Apply deterministic physics changes.
    }

    on removed() {
        // Release owned game resources.
    }
}
```

Initial lifecycle names: `ready`, `update`, `physicsUpdate`, `draw` (2D/custom rendering only), and `removed`. The runtime must specify callback order, delta-time units and error handling.

## 6. Input

```volt
input MoveForward: InputAction {
    keys: [Key.W, Key.Up];
    deadZone: 0.15;
}

function updatePlayer(delta: f32) returns void {
    when Input.pressed(Key.Space) {
        Player.jump();
    }

    variable horizontal: f32 = Input.axis("MoveLeft", "MoveRight");
    Player.move(horizontal * 5.0 * delta);
}
```

Input actions should abstract keyboard, controller, touch and other supported devices. Device-specific APIs must be capability-checked by the platform layer.

## 7. Physics and collision

```volt
component PhysicsBody: RigidBody3D {
    mass: 1.0;
    gravity: true;
    friction: 0.6;
}

component Hitbox: CollisionShape3D {
    shape: BoxShape {
        size: vector3(1.0, 1.0, 1.0);
    }
}

on collision(other: Node) {
    when other.hasTag("Enemy") {
        Health.damage(10);
    }
}
```

The engine must define collision layers/masks, continuous collision detection, fixed-step simulation, determinism guarantees and physics backend behavior.

## 8. Animation, audio and resources

```volt
animation Walk {
    source: asset("assets/player.anim");
    loop: true;
    speed: 1.0;
}

audio Footstep {
    source: asset("assets/footstep.ogg");
    spatial: true;
    volume: 0.8;
}
```

Resource loading must define path resolution, import settings, lifetime, asynchronous loading and failure diagnostics.

## 9. Rendering and materials

```volt
material Stone {
    shader: Shader.Standard;
    albedo: color(0.35, 0.38, 0.42, 1.0);
    roughness: 0.9;
    metallic: 0.0;
}
```

The rendering backend is an implementation choice behind the Volt Game API. The language syntax must not promise a graphics API or GPU feature that the selected platform cannot provide.

## 10. Build and run

Proposed CLI shape:

```sh
volt game check
volt game build --mode 2d
volt game build --mode 2.5d
volt game build --mode 3d
volt game run
```

The exact command names are provisional until the Volt CLI migration is implemented. Game builds must report target platform, renderer, asset-import failures and unsupported features.

## 11. Required compiler/runtime work

Implementation order:

1. Preserve and migrate the existing Xzuff Go frontend and RV64 backend; do not replace them with a new compiler.
2. Freeze the Volt Game grammar and add lexer/parser tests for each new declaration.
3. Add typed AST nodes for `game`, `scene`, `node`, `script`, `input`, `animation`, `audio` and `material`.
4. Add semantic validation for 2D/2.5D/3D mode compatibility, resource paths, node types and callback signatures.
5. Define a platform-neutral scene representation and resource pipeline.
6. Implement the 2D renderer and scene runtime first, then 2.5D, then 3D.
7. Add physics, input, animation and audio backends with conformance tests.
8. Add project templates and end-to-end game build tests.

## 12. Current status and non-claims

- Volt Lang Basic, AI and Hardware are outside the scope of this draft and must retain their existing user-authored syntax.
- This document proposes Volt Lang Game syntax; it does not mean the game parser or engine already exists.
- The existing Xzuff Go compiler is a narrow native-code milestone, not a complete compiler. Its supported subset and tests must be preserved during migration.
- No 2D, 2.5D or 3D game is claimed to build or run until an end-to-end test proves it.
