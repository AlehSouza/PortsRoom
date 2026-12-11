// PortsRoom: God of War: Ghost of Sparta settings for the shared PSP frontend (ports/psp-common).
#define GAME_TITLE "God of War - Ghost of Sparta"
#define GAME_DISC_IDS "UCUS98737"        // USA UMD (En, Fr, Es), as UMD_DATA.BIN says it
#define GAME_DISC_LABEL "UCUS-98737"
#define GAME_MENU_SMALL "God of War"
#define GAME_MENU_BIG "GHOST OF SPARTA"
#define GAME_MENU_BG1 0x5a1408  // blood red
#define GAME_MENU_BG2 0x0c0402
// The UMD's languages (the PSP system language picks one when the game boots).
#define GAME_LANGS "English|Français|Español"
#define GAME_LANGS_CORE "English|French|Spanish"
// Order: stick up, down, left, right, walk slowly (half stick), Cross, Square, Circle, Triangle,
// L, R, L+R together, Start, Select, D-pad up, down, left, right.
#define GAME_DEFAULT_KEYS \
  SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_LALT, \
  SDLK_SPACE, SDLK_j, SDLK_l, SDLK_k, \
  SDLK_q, SDLK_LSHIFT, SDLK_e, SDLK_RETURN, SDLK_TAB, \
  SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT
// What the buttons do in Ghost of Sparta (Cross..Select).
#define GAME_LABELS_PT "X (pular)", "Quadrado (ataque leve)", "Bola (agarrar/usar)", \
  "Triângulo (ataque forte)", "L (magia: + botão)", "R (defender)", "L+R (esquivar)", \
  "Start (pausa do jogo)", "Select (menu)"
#define GAME_LABELS_EN "X (jump)", "Square (light attack)", "Circle (grab/use)", \
  "Triangle (heavy attack)", "L (magic: + button)", "R (block)", "L+R (evade)", \
  "Start (game pause)", "Select (menu)"
