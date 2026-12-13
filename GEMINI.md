Estou criando um jogo junto com uma Engine própria em C++
Sem dependencias externas (Vulkan, OpenGL ou Bibliotecas como SDL) 

Meu objetivo agora é alimentar e criar uma engine que outras IAs 
consigam usar ele gastar menos tokens para entregar algo visto graficamente, mas sem 
sem depender de imagens para isso, com tudo sendo mostrado paralelamente através de texto

Essa primeira etapa terá 7 fases e você deve executar uma fase por vez e me entregar o código, nunca faça mais de uma fase por vez

C++20 estilo C, 
rasterizador próprio na CPU, 
assets em texto (.txt), 
build MinGW -static -mwindows

Fases concluídas: (3/7)

ETAPAS: (cada uma termina executável e verificável)

1 - Fundação: build, camada de SO, modo headless, parser de texto, testes
2 - Renderer 3D: matemática, rasterizador com z-buffer, luz e neblina, tiles em multithread
3 - Mundo: terreno em chunks com streaming, céu e água, interiores por portais, editor
4 - Personagem: modelo por partes em texto, caminhada procedural, colisão, câmera no ombro (spring-arm)
5 - Áudio: mixer e sintetizador, música como partitura em texto, SFX paramétricos
6 - RPG: NPCs, diálogo, inventário, missões, save/load, HUD
7 - Performance e fatia vertical: SIMD, LOD, vila + floresta + uma missão jogáveis.

---

## Contexto Técnico do Projeto (Referência para Próximas Fases)

### Arquitetura de Pastas e Módulos
- `src/core/`: `types.h` (`Arena`, `Str`, `file_read_all`, `file_write_all`), `parser.h` (`Lexer` DSL com `#`, `{ }`, `[ ]`, `"..."`).
- `src/math/`: `math3d.h` (`Vec2/3/4`, `Mat4` column-major RH, `AABB`, `camera_basis`, projeção NDC `[0, 1]`).
- `src/platform/`: `platform.h`, `platform_win32.cpp` (Win32 + GDI `StretchDIBits`, `Framebuffer` `0x00RRGGBB`, teclado + mouse, `platform_attach_console` com `setvbuf` sem buffer).
- `src/render/`:
  - `mesh.h` / `mesh.cpp`: `Mesh`, `Environment`, `Camera`, `PixelTag`, primitivas (`box`, `ground`, `rock`) e parsers reutilizáveis.
  - `renderer.h` / `renderer.cpp`: rasterizador CPU em tiles `32x32` multithread, Z-buffer, neblina, sky dome procedural (gradiente, sol, nuvens), água translúcida com especular e profundidade, stencil de portais (`portal_min_z`).
  - `font_bitmap.h`: fonte bitmap 3x5 procedural embutida em C++ (zero arquivos `.ttf` externos).
  - `text_view.h` / `text_view.cpp`: espelho textual paralelo (`TEXT_VIEW` 64x20 ASCII semântico + telemetria + objetos/portais visíveis).
- `src/world/`:
  - `terrain.h` / `terrain.cpp`: terreno procedural em chunks com streaming + histerese, água animada, edições esparsas persistentes (`TerrainEdit`), raycast.
  - `world.h` / `world.cpp`: zonas (`exterior` + interiores), portais bidirecionais (renderização por stencil + travessia contínua), carregamento e salvamento em `.txt`.
  - `editor.h` / `editor.cpp`: editor 3D in-engine (`Tab`), escultura de terreno, inserção/remoção de objetos e portais, gizmo 3D, undo (`Z`), salvar (`F5`) e recarregar (`F9`).
- `src/tests/`: `tests.cpp` (suíte automatizada `--test`).
- `assets/`: `config.txt`, `scene_demo.txt` (Fase 2), `world_phase3.txt` (Fase 3).

### Build e Verificação
- Compilador ativo: MinGW `g++` (`C:\msys64\ucrt64\bin\g++.exe`) via `build.bat` (`-std=c++20 -Wall -Wextra -O3 -march=native -static -mwindows`).
- Testes automatizados: `.\build\engine3d.exe --test` (deve retornar exit code `0`).
- Modo headless + espelho textual: `.\build\engine3d.exe --headless` (gera `build/headless_frame.ppm` e `build/headless_frame.txt`, além de imprimir `TEXT_VIEW` no console).
- Modo janela: `.\build\engine3d.exe` (`WASD`+Setas câmera, `Tab` Editor, `V` dump textual, `T` multithread, `F` neblina, `R` recarregar).

### Convenções Críticas (Evitar Regressões)
- **Sem dependências nem fontes externas**: não usar Vulkan/OpenGL/SDL/stb/imgui nem arquivos `.ttf`/`.otf`; toda UI/HUD usa `font_bitmap.h`.
- **Arenas**: dimensionar arenas com folga para `Renderer3D` (`ScreenTri` + buffers por pixel) e `TerrainStreamer`; usar scratch arena temporária para parsing de malhas antes de copiar para a arena permanente.
- **Determinismo por Tile**: qualquer novo efeito no rasterizador deve manter `single-thread == multi-thread` bit a bit.
- **Economia de Tokens em `.txt`**: preferir parâmetros procedurais e deltas esparsos (`terrain_edits`) em vez de despejar vértices crus repetitivos.
- **Espelho Textual Paralelo**: manter `tags` (`PixelTag`) atualizado em novos elementos visuais para que `--headless` e `V` continuem descrevendo a cena sem depender de imagens.
