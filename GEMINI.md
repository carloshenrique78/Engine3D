# Engine3D — Contexto Técnico e Arquitetura (Fases 1 a 6)

Engine 3D autoral e RPG low-poly desenvolvidos em **C++20 (estilo C)** do zero, sem bibliotecas gráficas ou de áudio externas (apenas Win32 API: `user32`, `gdi32`, `winmm`).

---

## 1. Premissas e Convenções Inegociáveis

* **Linguagem & Estilo:** C++20 em estilo C (structs simples, funções livres, sem exceções, sem RTTI, sem STL pesada em hot-paths).
* **Memória:** Alocação manual via **Arena Allocator** (`Arena`), sem `new`/`delete` espalhados (`RpgState* rpg` é alocado em `perm_arena`).
* **Assets em Texto:** Todo conteúdo (configuração, mundos, malhas, personagens, áudio, partituras e dados de RPG) é definido em arquivos `.txt` legíveis e lidos pelo `Lexer`/`Parser` próprio.
* **Renderização:** Rasterizador de software na CPU, *tile-based* multi-thread (`32x32`), Z-Buffer, stencil para portais, *fog* atmosférico, iluminação direcional e resolução interna baixa (`320x180`) ampliada via *nearest-neighbor* (`COLORONCOLOR`) para `1280x720` (escala 4x).
* **Áudio:** Síntese e mixagem PCM estéreo 16-bit (`44100 Hz`) em tempo real na CPU via `waveOut` (`winmm.lib`), com suporte a exportação `.wav` em modo `--headless`.
* **Build:**
  * Windows / MinGW (`build.bat`): `-std=c++20 -Wall -Wextra -O3 -march=native -static -mwindows`
  * CMake (`CMakeLists.txt`): Espelha exatamente os mesmos arquivos fonte e flags.
  * Executável abre **sem console em segundo plano**; modos `--test` e `--headless` reconectam ao terminal via `platform_attach_console()`.
* **Verificação Determinística:** Toda fase mantém suíte de testes unitários (`--test`) e simulação sem janela (`--headless`) que gera imagem (`PPM`), espelho textual (`TXT`) e áudio (`WAV`).

---

## 2. Estrutura de Arquivos Atual

```text
engine3d/
├── build.bat                      # Build MinGW/MSVC (-static -mwindows)
├── CMakeLists.txt                 # Build CMake espelhado
├── GEMINI.md                      # Este arquivo de contexto
├── assets/
│   ├── config.txt                 # Resolução, janela e FPS alvo
│   ├── scene_demo.txt             # Cena de exemplo da Fase 2
│   ├── world_phase3.txt           # Mundo exterior (chunks/água) + interior (Santuário) + portais
│   ├── character_hero.txt         # Modelo articulado do herói, física e câmera spring-arm
│   ├── audio_phase5.txt           # SFX paramétricos, instrumentos e partituras em texto
│   └── rpg_phase6.txt             # Dados de RPG da Fase 6 (carregado via rpg_load_from_file)
└── src/
    ├── main.cpp                   # Loop principal, headless, integração de sistemas (inclui RPG) e atalhos
    ├── core/
    │   ├── types.h                # Tipos fixos (i32, u32, f32, u8...), Arena, Str, ColorRGB
    │   └── parser.h               # Lexer/Parser genérico para arquivos .txt
    ├── math/
    │   └── math3d.h               # Vec3, Mat4, AABB, câmera e utilitários 3D
    ├── platform/
    │   ├── platform.h             # Interface de janela, tempo, input (KEY_COUNT no fim do enum), stats, console e áudio
    │   └── platform_win32.cpp     # Implementação Win32 (DIB, input, waveOut ring-buffer)
    ├── render/
    │   ├── mesh.h / mesh.cpp      # Malhas low-poly, primitivas (box/ground) e parser
    │   ├── renderer.h / .cpp      # Rasterizador multi-thread por tiles, Z-Buffer, Stencil, PixelTag
    │   ├── font_bitmap.h          # Suporte legado a bitmap font
    │   ├── hud.h / hud.cpp        # HUD (FPS/RAM/CPU/TEMP/IGPU), fonte "standart" (3x5), tags {font:nome} e helpers de painel
    │   └── text_view.h / .cpp     # Espelho textual ASCII 64x20 + telemetria de mundo, herói e áudio
    ├── world/
    │   ├── terrain.h / .cpp       # Terreno procedural em chunks com streaming, props e água
    │   ├── world.h / .cpp         # Zonas (exterior/interior), portais com stencil e renderização
    │   └── editor.h / .cpp        # Editor in-game (pincel de terreno, objetos, portais, undo, save/load)
    ├── game/
    │   ├── character.h / .cpp     # Personagem articulado, animação procedural, colisão e spring-arm
    │   └── rpg.h / .cpp           # Estado, input, colisão, render 3D, UI e eventos do RPG (Fase 6)
    ├── audio/
    │   └── audio.h / .cpp         # Sintetizador polifônico, ADSR, filtro LP, sequenciador e WAV
    └── tests/
        └── tests.cpp              # Suíte de testes unitários (18 confirmados até Fase 5; atualizar se Fase 6 adicionou novos)
```

---

## 3. O Que Foi Concluído (Fases 1 a 6)

### Fase 1 — Fundação

* `build.bat`, `CMakeLists.txt`, `Arena Allocator`, `Lexer/Parser` textual, `Framebuffer` e exportação `PPM`, camada Win32 de janela/tempo/input.
* Execução sem console auxiliar usando `-mwindows` + `platform_attach_console()` sob demanda.

### Fase 2 — Renderer 3D

* Matemática 3D (`Vec3`, `Mat4`, `camera_basis`, projeção perspectiva).
* Rasterizador software multi-thread por tiles `32x32`, Z-Buffer, iluminação direcional, *fog* atmosférico e `PixelTag`.
* Determinismo bit a bit entre execução single-thread e multi-thread.

### Fase 3 — Mundo e Editor

* Terreno procedural em chunks com streaming (`TerrainStreamer`), céu, nuvens e água animada.
* Zonas e interiores por **portais com stencil** (`exterior` <-> `santuario`) com travessia contínua.
* **Editor in-game (`TAB`)**: elevar, rebaixar, nivelar, suavizar terreno, posicionar objetos/portais, undo (`Z`), salvar (`F5`) e recarregar (`F9`) em texto.
* **Espelho Textual (`TEXT_VIEW` 64x20)** para inspeção em texto/IA (`V` e `--headless`).

### Fase 4 — Personagem, Colisão e Câmera Spring-Arm

* **Modelo articulado em texto (`assets/character_hero.txt`):** hierarquia de 6 partes (`torso`, `head`, `arm_l`, `arm_r`, `leg_l`, `leg_r`) com `pivot`, `offset`, `scale` e `color`.
* **Animação procedural:** estados `IDLE`, `WALK`, `RUN` e `JUMP` com balanço oposto de pernas/braços, *bobbing* do tronco, respiração e pose no ar.
* **Física e colisão 3D:** gravidade, pulo, `step_height`, colisão com terreno, objetos sólidos (AABB XZ), árvores/pedras dos chunks e travessia automática de portais pelo personagem.
* **Câmera no ombro (`SpringArmCamera`):** deslocamento lateral no ombro direito, órbita por setas/botão direito do mouse, zoom por scroll e **raycast de desvio de paredes e terreno** (encolhe instantâneo, retorno suave).
* **HUD e Fonte `"standart"` (`src/render/hud.*`):**
  * Caixa de status compacta no canto superior esquerdo (alternada com **`T`**), exibindo `FPS`, `RAM`, `CPU`, `TEMP` (ou `IGPU`, quando `cpu_temp_is_igpu`), `ZONA`, `CAM`, `SOM: ATIVADO/MUDO`, estado/posição do `HEROI` e mensagens de status do editor.
  * Telemetria de sistema coletada via `platform_query_system_stats(&hud.sys)` (atualizada a cada `0.5s`) e encerrada com `platform_sys_stats_shutdown()`.
  * Helpers de UI reutilizáveis: `hud_fill_rect_alpha`, `hud_draw_rect_border_alpha` e `hud_draw_panel`.
  * Sistema modular `BitmapFont` com registro por nome (`hud_register_font` / `hud_find_font`). Fonte padrão **`"standart"`** em grade **3x5** (`advance_x = 4`, `line_height = 7`).
  * Suporte a mistura de fontes na mesma linha via tags `{font:nome}` com alinhamento automático pela *baseline* (`hud_draw_text_rich`).
* `TEXT_VIEW` atualizado com `TAG_CHARACTER` (`@`) e telemetria do herói/spring-arm.

### Fase 5 — Áudio Sintetizado e Partituras em Texto

* **Camada Win32 (`platform_audio_*`):** ring-buffer de 4 buffers estéreo (`1024` frames @ `44100 Hz`) via `waveOut`.
* **Sintetizador polifônico (`src/audio/audio.*`):**
  * 24 vozes simultâneas, osciladores `sine`, `triangle`, `square`, `saw` e `noise`.
  * Envoltório ADSR, filtro passa-baixa de 1 polo, vibrato, *panning* estéreo e *soft-clipping* (`tanh`).
* **Assets em texto (`assets/audio_phase5.txt`):**
  * **SFX paramétricos:** `step_grass`, `step_stone`, `step_water`, `jump`, `land`, `portal` e `ui_toggle`.
  * **Instrumentos:** `flute`, `harp`, `bass_warm`, `pad_mystic`.
  * **Partituras multicanal:** `exterior_theme` (96 BPM, loop) e `sanctuary_theme` (68 BPM, loop), com troca automática ao atravessar o portal.
* **Eventos do personagem (`CharEventFlags`):** `character_update` detecta passadas por tipo de piso (grama, pedra, água), pulo, pouso e portal.
* **Modo `--headless`:** gera `build/headless_audio.wav` (1.0s estéreo) além de `PPM` e `TXT`.
* `TEXT_VIEW` exibe status do áudio, música ativa, compasso/batida, vozes e pico.
* **Tecla `M`:** alterna mudo/ativo (`audio.muted` / `hud.audio_enabled`) com feedback `"SOM MUDO [M]"` / `"SOM ATIVADO [M]"` no HUD.

### Fase 6 — Sistemas de RPG (`src/game/rpg.*` e `assets/rpg_phase6.txt`)

* **Inicialização e vínculo com zonas (`src/main.cpp`):**
  * Alocado como ponteiro na arena permanente: `RpgState* rpg = arena_push_array<RpgState>(&perm_arena, 1);`.
  * Carregado via `rpg_load_from_file(&perm_arena, rpg, "assets/rpg_phase6.txt")` e conectado às zonas com `rpg_bind_world_zones(rpg, &world)`.
  * Ao recarregar o mundo (`R` ou `editor_reload`), `rpg_bind_world_zones(rpg, &world)` é chamado novamente.
* **Integração no loop principal (`main.cpp`):**
  * **Input:** `bool rpg_blocks_move = rpg_handle_input(rpg, &hero, &spring_cam, &world, input, !editor.active && !hud.free_cam_mode);`. Quando verdadeiro, zera `hero.vel` e executa apenas `character_update_animation` e `world_update`.
  * **Colisão e lógica:** `rpg_resolve_hero_collision(rpg, &hero)` roda após `character_update`; `rpg_update(rpg, &hero, &world, dt)` roda tanto no modo interativo quanto no `--headless` (`dt = 1.0f / 60.0f`).
  * **Passada 3D (`render_character_overlay_pass`):** assinatura atualizada para receber `const RpgState* rpg` antes de `const World* world` — `(ch, rpg, world, renderer, fb, enable_fog, use_multithread)` — e chama `if (rpg) rpg_render_world(rpg, world, renderer);` após `character_render`.
  * **UI 2D:** `rpg_draw_ui(rpg, &world, &editor, hud.visible, hud.font_name, &fb)` é desenhado após `hud_draw` e antes de `platform_present_framebuffer`.
  * **Guarda de `ESC`:** `if (input.pressed[KEY_ESCAPE] && rpg->panel == RPG_PANEL_NONE) break;` evita fechar a aplicação com painel de RPG aberto.
* **Painéis e atalhos confirmados (`rpg_handle_input`):**
  * Estados de painel identificados: `RPG_PANEL_NONE`, `RPG_PANEL_INVENTORY` (alternado com `KEY_I`, zera `selected_idx`) e `RPG_PANEL_JOURNAL` (alternado com `KEY_J`, zera `selected_idx`), permitindo troca direta entre Inventário e Diário.
  * Teclas `KEY_F6` e `KEY_F7` tratadas em `src/game/rpg.cpp` (linhas 807 e 816).
* **Eventos de áudio do RPG (`dispatch_rpg_audio` em `src/main.cpp`):**
  * Consome e limpa `rpg->frame_events` (`RPG_EVT_NONE`) a cada frame:
    * `RPG_EVT_QUEST_COMPLETE` -> `portal` (vol `0.72f`, pitch `1.15f`)
    * `RPG_EVT_QUEST_UPDATE` -> `ui_toggle` (vol `0.95f`, pitch `1.45f`)
    * `RPG_EVT_ITEM_PICKUP` -> `ui_toggle` (vol `0.90f`, pitch `1.32f`)
    * `RPG_EVT_ITEM_USE` -> `ui_toggle` (vol `0.85f`, pitch `1.22f`)
    * `RPG_EVT_SAVE_OK` -> `ui_toggle` (vol `0.80f`, pitch `1.18f`)
    * `RPG_EVT_LOAD_OK` -> `ui_toggle` (vol `0.80f`, pitch `0.94f`)
    * `RPG_EVT_INTERACT` -> `ui_toggle` (vol `0.75f`, pitch `1.05f`)
* **Contratos críticos e correções registradas (para leitura por IAs):**
  * **`src/platform/platform.h` (`KEY_COUNT`):** `KEY_COUNT` precisa ser sempre o **último** item do `enum` de teclas (após `KEY_I`, `KEY_J`, `KEY_F6`, `KEY_F7`). Quando estava na posição `34`, índices `35..38` causavam acesso fora dos limites em `InputState::pressed[KEY_COUNT]` (`-Warray-bounds=`). Alterar `KEY_COUNT` muda `sizeof(InputState)` e exige recompilação completa (*clean rebuild*).
  * **`src/render/hud.cpp`:** `hud_draw_rect_border_alpha` deve chamar `hud_fill_rect_alpha` (não `fill_rect_alpha`).
  * **`src/main.cpp`:** manter apenas **um** bloco de update/render pós-`rpg_handle_input` no loop principal (um bloco duplicado legado com `&rpg_state` e redeclaração de `stats` foi removido; a variável correta é o ponteiro `rpg`).

---

## 4. Comandos e Testes

| Comando | Função |
| :--- | :--- |
| `build.bat` | Compila `build\engine3d.exe` |
| `build\engine3d.exe` | Abre a janela interativa (sem console) |
| `build\engine3d.exe --test` | Roda a suíte de testes unitários (18/18 confirmados até Fase 5) |
| `build\engine3d.exe --headless` | Simula 60 frames e exporta `build/headless_frame.ppm`, `build/headless_frame.txt` e `build/headless_audio.wav` |

### Controles Principais

* **Personagem (3ª pessoa):** `W/A/S/D` mover | `Shift` correr | `Espaço` pular | `Botão Direito` / `Setas` orbitar câmera | `Scroll` zoom.
* **RPG (Fase 6):** `I` Inventário | `J` Diário/Missões | `F6` / `F7` atalhos rápidos do RPG (confirmar ação em `src/game/rpg.cpp`).
* **Câmera Livre (`C`):** `W/A/S/D` mover | `E/Espaço` subir | `Q/Shift` descer | `Setas` olhar.
* **Geral:** `T` alternar HUD/UI | `M` mutar/ativar som | `F` neblina | `V` salvar `TEXT_VIEW` | `R` recarregar mundo (e religar zonas do RPG) | `TAB` Editor | `ESC` sair (quando `RPG_PANEL_NONE`).
* **Editor (`TAB`):** `Clique Esq.` aplicar | `1..4` terreno | `5` objeto | `6` portal | `[/]` raio | `G` prefab/amostrar altura | `Z` undo | `F5` salvar | `F9` carregar.

---

## 5. Próximas Etapas (Roadmap)

* **Fase 7 — Fatia Vertical Jogável & Otimização:**
  * Vila e floresta com uma missão completa do início ao fim.
  * LOD (*Level of Detail*) para malhas distantes e otimização SIMD (AVX2) no rasterizador com fallback seguro.
