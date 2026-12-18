## Controles e Comandos

### Execução (Linha de Comando)

| Comando | Descrição |
| :--- | :--- |
| `.\build.bat` | Compila o código e gera o arquivo `engine3d.exe` |
| `build\engine3d.exe` | Inicia o jogo/engine em modo janela interativa |
| `build\engine3d.exe --test` | Executa a suíte completa de testes automatizados no console |
| `build\engine3d.exe --headless` | Simula 60 frames sem abrir janela e exporta `build/headless_frame.ppm` e `build/headless_frame.txt` |

---

### Geral e Interface (HUD / Debug)

| Tecla | Ação |
| :--- | :--- |
| `T` | Mostra ou oculta a caixa de status (HUD) no canto superior esquerdo |
| `C` | Alterna entre **Câmera no Ombro (3ª Pessoa)** e **Câmera Livre** |
| `F` | Liga ou desliga a neblina atmosférica (*fog*) |
| `V` | Captura o **Espelho Textual** (mapa ASCII + telemetria), exibe no console e salva em `build/live_text_view.txt` |
| `R` | Recarrega o mundo do zero a partir de `assets/world_phase3.txt` |
| `TAB` | Ativa ou desativa o **Modo Editor** |
| `ESC` | Fecha a aplicação |

---

### Modo Personagem (3ª Pessoa)

| Entrada | Ação |
| :--- | :--- |
| `W` `A` `S` `D` | Movimenta o personagem relativo à direção da câmera |
| `Shift` | Corre (aumenta a velocidade de deslocamento e a cadência dos passos) |
| `Espaço` | Salta |
| `Botão Direito do Mouse` (arrastar) | Orbita a câmera no ombro ao redor do personagem |
| `Setas Direcionais` | Rotaciona a câmera (yaw e pitch) |
| `Roda do Mouse` (Scroll) | Aproxima ou afasta o zoom da câmera (*spring-arm*) |

---

### Modo Câmera Livre

| Entrada | Ação |
| :--- | :--- |
| `W` `A` `S` `D` | Move a câmera horizontalmente |
| `E` / `Espaço` | Sobe a câmera |
| `Q` / `Shift` | Desce a câmera |
| `Setas Direcionais` | Olha ao redor (yaw e pitch) |

---

### Modo Editor (`TAB`)

| Entrada | Ação |
| :--- | :--- |
| `Botão Esquerdo do Mouse` | Aplica o pincel no terreno ou posiciona o objeto/portal selecionado |
| `1` | Ferramenta: **Elevar Terreno** (*Raise*) |
| `2` | Ferramenta: **Rebaixar Terreno** (*Lower*) |
| `3` | Ferramenta: **Nivelar Terreno** (*Flatten*) |
| `4` | Ferramenta: **Suavizar Terreno** (*Smooth*) |
| `5` | Ferramenta: **Posicionar Objeto** (*Pine Tree*, *Rock*, *Box*, *Crystal*) |
| `6` | Ferramenta: **Posicionar Portal** |
| `[` / `]` | Diminui ou aumenta o raio do pincel |
| `G` | Alterna o modelo (*prefab*) selecionado ou amostra a altura de nivelamento |
| `Z` | Desfaz (*Undo*) a última alteração no terreno ou último objeto/portal inserido |
| `F5` | Salva todas as alterações do mundo no arquivo texto (`assets/world_phase3.txt`) |
| `F9` | Carrega o mundo salvo do arquivo texto |