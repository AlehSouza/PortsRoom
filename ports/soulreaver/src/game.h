// PortsRoom: Legacy of Kain: Soul Reaver settings for the shared PS1 frontend (ports/psx-common).
#define GAME_TITLE "Legacy of Kain - Soul Reaver"
#define GAME_CD_IDS "SLUS00708"          // USA disc, as the core reads it
#define GAME_CD_LABEL "SLUS-00708"
#define GAME_MENU_SMALL "Legacy of Kain"
#define GAME_MENU_BIG "SOUL REAVER"
#define GAME_MENU_BG1 0x1c3a3a  // spectral teal
#define GAME_MENU_BG2 0x050a0c
// Order: up, down, left, right, walk slowly (half stick), X, square, circle, triangle,
// L1, R1, L2, R2, Start, Select.
#define GAME_DEFAULT_KEYS \
  SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_LALT, \
  SDLK_SPACE, SDLK_j, SDLK_k, SDLK_l, \
  SDLK_c, SDLK_LSHIFT, SDLK_q, SDLK_e, SDLK_RETURN, SDLK_TAB
// Soul Reaver's PS1 controls (manual / StrategyWiki).
#define GAME_LABELS_PT "X (pular/planar)", "Quadrado (ação/atacar)", "Bola (devorar alma)", \
  "Triângulo (golpe fatal)", "L1 (agachar)", "R1 (andar furtivo)", "L2 (câmera esq.)", \
  "R2 (câmera dir.)", "Start (pausa do jogo)", "Select (glifos)"
#define GAME_LABELS_EN "X (jump/glide)", "Square (action/attack)", "Circle (devour soul)", \
  "Triangle (finisher)", "L1 (crouch)", "R1 (sneak)", "L2 (camera left)", \
  "R2 (camera right)", "Start (game pause)", "Select (glyphs)"
