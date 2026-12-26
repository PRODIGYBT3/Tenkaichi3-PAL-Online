// (PAL port) The settings window's rows in the menus' looks (menus v5, mockups/v5): the label on the left, what it is set
// to on the right, the whole line lit while it is chosen; left / right change it, with the keyboard or a controller. The
// tabs call Row::Checkbox and so on in place of ImGui's: in the classic window these are ImGui's own, unchanged. What is
// said of a row (its name in Spanish, what it does) is the table's; the search looks through it. Included by ui.cpp.
struct RowText { const char *en, *es, *help; int tab; };
static const RowText kRows[] = {
    {"Low-end PC mode", "Modo PC modesto", "Para un PC que no llega: 1x, 30 FPS y efectos ligeros. Se pone solo si hace falta; al quitarlo, todo vuelve a como estaba.", 0},
    {"Internal resolution", "Resolución interna", "La nitidez del juego. 1x es la de la PlayStation 2; más alta usa más memoria de vídeo.", 0},
    {"Aspect ratio", "Forma de la imagen", "Más ancha que 4:3 enseña más combate a los lados.", 0},
    {"2D filtering", "Filtro 2D", "Cómo se dibujan los menús, el texto y el marcador por encima de 1x.", 0},
    {"Full screen", "Pantalla completa", "También con la tecla F11.", 0},
    {"V-sync", "V-sync", "Cada imagen espera a la pantalla: sin cortes, con algo más de retardo.", 0},
    {"Skip pictures instead of slowing down", "Saltar imágenes en vez de ir lento", "Si el PC no llega, el juego mantiene su velocidad y enseña menos imágenes.", 0},
    {"Low input lag (experimental)", "Menos retardo (experimental)", "La imagen sigue antes a tu pulsación. No se usa en línea; en un PC justo puede dar tirones.", 0},
    {"Render on a second processor core (experimental, after a restart)", "Dibujar en otro núcleo (experimental)", "Más rápido si el procesador es lo lento. Se aplica al reiniciar.", 0},
    {"Display", "Monitor", "En qué pantalla se abre. Se aplica al reiniciar.", 0},
    {"Renderer", "Renderizador", "Vulkan es más rápido; OpenGL, para PC sin Vulkan. Se aplica al reiniciar.", 0},
    {"FPS (im\xc3\xa1genes por segundo)", "FPS", "Imágenes por segundo en combate. La velocidad del juego y el online no cambian. F9 lo quita y lo pone.", 0},
    {"Menu size", "Tamaño del menú", "El tamaño de esta ventana, el chat y los avisos.", 0},
    {"Show frame rate, and the connection in an online match", "Mostrar FPS y conexión", "Un contador en la esquina, y la conexión en las partidas en línea.", 0},
    {"New character and stage select", "Nueva selección de personajes y escenarios", "Combates por equipos: cada jugador elige solo en su pantalla en una línea de sagas (en el mismo PC, por turnos), luego se revelan los dos equipos y los escenarios son portales con sus horas del día y los votos de los dos. En línea, para el escenario vale lo que tenga el anfitrión. Desactivado: las pantallas originales.", 0},
    {"Texture pack (none found)", "Texturas (no hay ninguna)", "Pon las texturas (.dds o .png) en la carpeta «textures», junto al juego.", 0},
    {"Outline", "Contorno", "La línea negra alrededor de los luchadores.", 1},
    {"See-through tint", "Silueta tras el escenario", "El tinte que enseña a un luchador detrás del decorado.", 1},
    {"Depth tint", "Tinte de lejanía", "La bruma que colorea lo lejano.", 1},
    {"Glare and glow", "Brillos y destellos", "El resplandor de lo luminoso y del cielo.", 1},
    {"Distance blur", "Desenfoque de lejanía", "El fondo lejano, más suave.", 1},
    {"Movement blur", "Desenfoque de movimiento", "El decorado se difumina cuando la vista se mueve deprisa.", 1},
    {"Weather", "Clima", "El polvo o la niebla de algunos escenarios. Sin él, esos escenarios van más rápido.", 1},
    {"Weather amount", "Cantidad de clima", "Poco: la mitad de la bruma.", 1},
    {"Glow strength", "Fuerza del aura", "El brillo de los luchadores y sus auras. 100 % es el de la PlayStation 2; de fábrica, 60 %.", 1},
    {"Glare strength", "Fuerza de los destellos", "El resplandor del cielo y la luz. 100 % es el de la PlayStation 2; de fábrica, 60 %.", 1},
    {"Sharp stage blur", "Desenfoque nítido", "El desenfoque del escenario conserva el detalle de la resolución interna.", 1},
    {"Music", "Música", "El volumen de la música del juego.", 2},
    {"Sound effects", "Efectos de sonido", "Golpes, explosiones y sonidos de los menús.", 2},
    {"Voices", "Voces", "Las voces de los luchadores y los diálogos.", 2},
    {"Stage sounds", "Sonidos del escenario", "El viento, el agua y demás sonidos del lugar.", 2},
    {"Music follows game speed", "La música sigue la velocidad", "Si el juego va más rápido o más lento, la música también.", 2},
    {"M\xc3\xbasica del juego", "Música del juego", "Apaga solo la música original: voces, efectos y escenarios siguen.", 2},
    {"M\xc3\xbasica personal", "Música personal", "Tus canciones (MP3, FLAC o WAV), una tras otra y sin cortes.", 2},
    {"Orden", "Orden de tus canciones", "En orden o al azar.", 2},
    {"Volumen de tu m\xc3\xbasica", "Volumen de tu música", "Solo el de tus canciones.", 2},
    {"Language", "Idioma del juego", "Entre los que trae tu disco y las traducciones instaladas.", 3},
    {"Show language selector at startup", "Preguntar el idioma al empezar", "Enseña la lista de idiomas cada vez que se abre el juego.", 3},
    {"Menu font", "Letra de los menús", "La original usa las imágenes del juego.", 3},
    {"Battle font", "Letra del combate", "Los anuncios y el texto del marcador.", 3},
    {"Dialogue / UI font", "Letra de los diálogos", "Diálogos, subtítulos y textos corrientes.", 3},
    {"HUD Style", "Posición del marcador", "Dónde van las barras de vida en una pantalla ancha.", 3},
    {"Menus", "Forma de los menús", "Cómo llenan los menús del juego una pantalla ancha.", 3},
    {"Side bars", "Barras laterales", "Qué se ve a los lados cuando la imagen es más estrecha que la ventana.", 3},
    {"Clashes: Square counts as a direction", "Choques: Cuadrado cuenta", "En un choque, cada pulsación de Cuadrado vale como una dirección. Vale en línea.", 4},
    {"per press", "Valor de cada pulsación", "Cuánto vale una pulsación de Cuadrado.", 4},
    {"Controller", "Mando", "Qué mando usa este jugador.", 4},
    {"Vibration", "Vibración", "La vibración del juego en el mando de este jugador.", 4},
    {"Strength", "Fuerza de la vibración", "La de este mando.", 4},
    {"Game speed", "Velocidad del juego", "Solo sin conexión. 100 % es la del juego; 114 %, la de competición.", 5},
    {"Check for updates", "Buscar actualizaciones", "Mira ahora mismo si hay una versión nueva, la descarga y pregunta antes de instalarla. Al abrir el juego también se busca sola.", 6},
    {"Skip logos", "Saltar los logos", "Desde el próximo arranque.", 6},
    {"Skip intro video", "Saltar el vídeo inicial", "Desde el próximo arranque.", 6},
    {"Skip copyright page", "Saltar la página legal", "Desde el próximo arranque.", 6},
    {"Hide the mouse pointer during play", "Ocultar el puntero al jugar", "Sigue viéndose en esta ventana y en el chat.", 6},
    {"Quick saving", "Guardado rápido", "Guarda y carga sin las páginas de la tarjeta de memoria.", 6},
    {"Estilo del men\xc3\xba", "Estilo del menú", "Clásico, DBZ o DB GT. Se aplica al momento.", 6},
    {"Efectos del men\xc3\xba", "Efectos del menú", "Rayos, brillos, órbitas, emblemas y movimiento.", 6},
    {"Fondo animado", "Fondo animado", "Las capas del espacio, el ki y los destellos.", 6},
    {"Sonidos del men\xc3\xba", "Sonidos del menú", "Los sonidos al moverse, confirmar y volver. No tocan el combate.", 6},
    {"Volumen de los sonidos del men\xc3\xba", "Volumen de los sonidos", "Solo los del menú.", 6},
    {"End an online match on a desync", "Cortar si hay desincronización", "Si los dos juegos dejan de coincidir, la partida termina. Si no, solo se avisa.", 7},
    {"Online chat", "Chat en línea", "Tab abre una línea, Intro la envía y Esc la guarda.", 7},
    {"Chat size", "Tamaño del chat", "Cuánto ocupa y cuántas líneas enseña.", 7},
    {"List Dragon Net Battle in the main menu", "Dragon Net Battle en el menú", "Añade la entrada antigua al menú principal.", 7},
    {"Z Counter fix", "Arreglo del Z Counter", "No pierde un contraataque válido cuando tu movimiento cambia la pose. Solo sin conexión.", 9},
    {"Bombardment fix", "Arreglo del bombardeo", "No corta la cadena de ráfagas por un solo cuadro. Solo sin conexión.", 9},
};
static const char *const kWords[][2] = { // (what the options are set to, and the buttons)
    {"Smooth", "Suave"}, {"Sharp (console)", "Nítido (consola)"}, {"Chosen by the desktop", "El del sistema"}, {"Full", "Todo"}, {"Light", "Poco"},
    {"At the screen's edges", "En los bordes"}, {"At the edges, long health bars", "Bordes, barras largas"}, {"In the middle, as in 4:3", "En el centro (4:3)"},
    {"Stretched", "Estirados"}, {"Widescreen (beta)", "Panorámicos (beta)"}, {"Black", "Negras"}, {"Border", "Con borde"}, {"Fighter panels", "Luchadores"},
    {"Compact", "Pequeño"}, {"Large", "Grande"}, {"4:3 (original)", "4:3 (original)"}, {"Original", "Original"}, {"None", "Ninguno"},
    {"Unlock everything...", "Desbloquear todo..."}, {"Reset", "Volver a 100 %"}, {"Reset to defaults", "Valores de fábrica"}, {"Player 1", "Jugador 1"}, {"Player 2", "Jugador 2"},
    {"Open Dragon Net Battle", "Abrir Dragon Net Battle"}, {"Advanced", "Avanzado"}, {"Unlock", "Desbloquear"}, {"Cancel", "Cancelar"}, {"Done.", "Hecho."},
    {"Left stick", "Stick izquierdo"}, {"Right stick", "Stick derecho"}, {"Left trigger", "Gatillo izquierdo"}, {"Right trigger", "Gatillo derecho"}, {"up", "arriba"}, {"down", "abajo"},
    {"left", "izquierda"}, {"right", "derecha"}, {"no controller", "sin mando"}, {" pressed", " pulsado"}, {"Test", "Probar"}, {"(this controller has none)", "(este mando no tiene)"},
    {"press a key...", "pulsa una tecla..."}, {"press a button...", "pulsa un botón..."}, {"Controller", "Mando"}, {"Open this window", "Abrir esta ventana"}, {"Open online chat", "Abrir el chat en línea"},
    {"Online split screen", "Pantalla dividida online"}, {"(key taken by a game button)", "(tecla ya usada por el juego)"}, {"D-pad up", "Cruceta arriba"}, {"D-pad down", "Cruceta abajo"},
    {"D-pad left", "Cruceta izquierda"}, {"D-pad right", "Cruceta derecha"}, {"Cross", "X"}, {"Circle", "Círculo"}, {"Square", "Cuadrado"}, {"Triangle", "Triángulo"},
    {"A / Cross", "A / X"}, {"B / Circle", "B / Círculo"}, {"X / Square", "X / Cuadrado"}, {"Y / Triangle", "Y / Triángulo"}, {"Left shoulder", "L1 / LB"}, {"Right shoulder", "R1 / RB"},
    {"Left stick click", "Pulsar stick izquierdo"}, {"Right stick click", "Pulsar stick derecho"}, {"Left stick up", "Stick izq. arriba"}, {"Left stick down", "Stick izq. abajo"},
    {"Left stick left", "Stick izq. izquierda"}, {"Left stick right", "Stick izq. derecha"}, {"Right stick up", "Stick der. arriba"}, {"Right stick down", "Stick der. abajo"},
    {"Right stick left", "Stick der. izquierda"}, {"Right stick right", "Stick der. derecha"},
    {"Sticks, triggers and vibration", "Sticks, gatillos y vibración"}, {"Action", "Acción"}, {"Keyboard", "Teclado"},
    {"Unlock everything: all characters, stages, music and items, and the largest amount of Zenni. This is a debug function the game's developers left in.",
     "Desbloquear todo: personajes, escenarios, música, objetos y el máximo de Zenni. Es una función que dejaron los creadores del juego."},
    {"It also empties your records list, and it becomes permanent the next time the game saves. Use it after your save has been loaded (from the main menu on).",
     "También vacía tu lista de récords, y queda para siempre la próxima vez que el juego guarde. Úsalo con tu partida ya cargada."},
    {"Your records list will be emptied. This cannot be undone once the game saves.", "Tu lista de récords se vaciará. No se puede deshacer cuando el juego guarde."},
    {"Fixes for the original game's fighting mechanics, made by the community. Each one changes how fights play, so they are off by default. They apply from the next fight, offline only: online matches and replays always use the game's original rules.",
     "Arreglos de la comunidad a las mecánicas de combate. Cambian cómo se juega, así que vienen apagados. Valen desde el próximo combate y solo sin conexión."},
    {"Dragon Net Battle is the first online window of this port. Tenkaichi Budokai Online (the main menu) does everything it does: lobbies by code or by address, and quick matches.",
     "Dragon Net Battle es la primera ventana en línea de este port. El menú online hace todo lo que hacía ella."},
    {"Choose a binding, then press the new key or button. Esc keeps it, Delete clears it;", "Elige una casilla y pulsa la tecla o el botón nuevo. Esc la deja igual, Supr la borra;"},
    {"with a controller, press nothing for five seconds to keep it.", "con mando, no pulses nada durante cinco segundos para dejarla."},
};

namespace Row {
static bool sOn, sStone;         // the rows are drawn (a style that is not the classic), in stone
static bool sAny, sCommit, sActive; // the last item is a row; it was just changed for good; its slider is held
static ImGuiID sHot, sNavSeen;   // the row that is lit
static const char *sHelp, *sHotName;
static const char *sJump;        // the search's choice: that row is gone to
static bool sFirst;              // the section's first row is gone to
static double sMovedAt = -9.0, sFlashAt = -9.0;
static ImGuiID sFlash;

static bool spanish() { return sOn && Port_Setting("net_menu_lang", 0) != 1; }
static const RowText *find(const char *label) {
    for (const RowText &r : kRows) if (strcmp(r.en, label) == 0) return &r;
    return NULL;
}
static const char *tr(const char *s) {
    if (!spanish() || s == NULL) return s;
    for (const auto &w : kWords) if (strcmp(w[0], s) == 0) return Port_Pt(w[1]);
    return Port_Pt(s);
}
static void begin(bool on, bool stone) {
    sOn = on;
    sStone = stone;
    sAny = false;
    sHelp = sHotName = NULL;
}
static void sound(int id) {
    if (Port_Setting("net_menu_sfx", 1) != 0) Port_MenuSfx(id);
}

struct Box { ImVec2 a, b; bool press, hot; ImGuiID id; float x1; };

// the line itself: lit when it is chosen; its name on the left. The control's side starts at b.x - w.
static Box line(const char *label, float controlW, int key) {
    ImGuiContext &g = *ImGui::GetCurrentContext();
    Box o;
    const RowText *t = find(label);
    char shown[160];
    const char *cut = strstr(label, "##");
    SDL_snprintf(shown, sizeof(shown), "%.*s", cut != NULL ? (int)(cut - label) : 150, label);
    const char *name = spanish() && t != NULL ? Port_Pt(t->es) : Port_Pt(shown);
    float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFontSize() * 2.05f;
    if (w < 60.0f) w = 60.0f;
    ImGui::PushID(label);
    o.a = ImGui::GetCursorScreenPos();
    o.b = ImVec2(o.a.x + w, o.a.y + h);
    o.id = ImGui::GetID("##row");
    bool jump = sJump != NULL && strcmp(sJump, label) == 0;
    if (jump || sFirst) {
        ImGui::SetKeyboardFocusHere();
        if (jump) {
            sFlash = o.id;
            sFlashAt = ImGui::GetTime();
            sJump = NULL;
        }
        sFirst = false;
        sHot = o.id;
    }
    ImGui::SetNextItemAllowOverlap();
    o.press = ImGui::InvisibleButton("##row", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    if (key >= 0) IMGUI_TEST_ENGINE_ITEM_INFO(o.id, name, g.LastItemData.StatusFlags | ImGuiItemStatusFlags_Checkable | (key ? ImGuiItemStatusFlags_Checked : 0));
    else IMGUI_TEST_ENGINE_ITEM_INFO(o.id, name, g.LastItemData.StatusFlags); // (the screen reader's: ui_a11y.cpp)
    // (v57.3) the row a section opens on is lit, but ImGui activates nothing until the arrows have been used once
    if (!o.press && sHot == o.id && g.NavId == o.id && !g.NavCursorVisible && g.ActiveId == 0 && !(g.CurrentItemFlags & ImGuiItemFlags_Disabled) &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
         ImGui::IsKeyPressed(ImGuiKey_NavGamepadActivate, false))) {
        o.press = true;
        ImGui::SetNavCursorVisible(true);
    }
    if (ImGui::IsItemFocused() && sNavSeen != o.id) { // (the keyboard or the controller came to it)
        sNavSeen = o.id;
        if (sHot != o.id) sound(0);
        sHot = o.id;
        sMovedAt = ImGui::GetTime();
    }
    if (ImGui::IsItemHovered() && (g.IO.MouseDelta.x != 0.0f || g.IO.MouseDelta.y != 0.0f) && sHot != o.id && g.ActiveId == 0) {
        sHot = o.id;
        sNavSeen = o.id;
        sMovedAt = ImGui::GetTime();
        ImGui::SetFocusID(o.id, ImGui::GetCurrentWindow());
        sound(0);
    }
    o.hot = sHot == o.id;
    ImGuiStorage *st = ImGui::GetStateStorage();
    float *lit = st->GetFloatRef(ImGui::GetID("lit"), 0.0f);
    bool still = Port_Setting("net_menu_fx", 0) == 2;
    *lit += ((o.hot ? 1.0f : 0.0f) - *lit) * (still ? 1.0f : ImSaturate(g.IO.DeltaTime * 16.0f));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float round = sStone ? 4.0f : h * 0.28f, push = *lit * h * 0.18f;
    ImVec2 a(o.a.x + push, o.a.y + h * 0.04f), b(o.b.x - h * 0.18f + push, o.b.y - h * 0.04f);
    dl->AddRectFilled(a, b, ImGui::GetColorU32(sStone ? IM_COL32(70, 110, 170, 34) : IM_COL32(130, 96, 240, 36)), round);
    if (*lit > 0.01f) {
        int v0 = dl->VtxBuffer.Size;
        dl->AddRectFilled(a, b, ImGui::GetColorU32(IM_COL32(255, 255, 255, (int)(255 * *lit))), round);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, a, ImVec2(b.x, a.y), sStone ? IM_COL32(255, 192, 106, 255) : IM_COL32(255, 222, 130, 255),
                                                      sStone ? IM_COL32(240, 126, 40, 255) : IM_COL32(255, 154, 60, 255));
        if (!still) { // a beam crosses it, now and then
            float p = fmodf((float)ImGui::GetTime() - (float)sMovedAt, 3.2f) / 0.9f;
            if (o.hot && p < 1.0f) {
                float x = a.x + (b.x - a.x) * p, bw = h * 1.6f;
                dl->PushClipRect(a, b, true);
                dl->AddRectFilledMultiColor(ImVec2(x - bw, a.y), ImVec2(x, b.y), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 110), IM_COL32(255, 255, 255, 110), IM_COL32(255, 255, 255, 0));
                dl->PopClipRect();
            }
        }
    }
    float flash = (float)(ImGui::GetTime() - sFlashAt);
    if (sFlash == o.id && flash < 1.2f) {
        float m = flash * h * 0.5f;
        dl->AddRect(ImVec2(a.x - m, a.y - m), ImVec2(b.x + m, b.y + m), IM_COL32(255, 240, 190, (int)(255 * (1.0f - flash / 1.2f))), round + m, 0, 3.0f);
    }
    ImU32 col = ImGui::GetColorU32(*lit > 0.5f ? IM_COL32(42, 20, 4, 255) : IM_COL32(246, 237, 217, 255));
    float fs = ImGui::GetFontSize(), room = w - controlW - h * 0.9f;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, name);
    if (ts.x > room && room > 10.0f) fs *= ImMax(0.72f, room / ts.x); // (a long name: smaller, never cut into the control)
    dl->PushClipRect(o.a, ImVec2(o.a.x + push + h * 0.45f + room + h * 0.3f, o.b.y), true);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x + h * 0.36f, (o.a.y + o.b.y - fs) * 0.5f), col, name);
    dl->PopClipRect();
    if (o.hot) {
        static char kept[160]; // (the name may be this call's own)
        SDL_strlcpy(kept, name, sizeof(kept));
        sHotName = kept;
        sHelp = spanish() && t != NULL ? Port_Pt(t->help) : NULL;
    }
    o.x1 = b.x - h * 0.28f;
    o.a = ImVec2(o.x1 - controlW, o.a.y);
    ImGui::PopID();
    sAny = true;
    sCommit = sActive = false;
    return o;
}
// left or right was pressed on the chosen row: -1, 1, 0 (the move between items it would have been is called off)
static int side(const Box &o) {
    ImGuiContext &g = *ImGui::GetCurrentContext();
    if (!o.hot || g.NavId != o.id || (g.CurrentItemFlags & ImGuiItemFlags_Disabled)) return 0;
    int d = ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) ? 1 :
            ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ? -1 : 0;
    if (d != 0) ImGui::NavMoveRequestCancel();
    return d;
}
static ImU32 ink(const Box &o) { return ImGui::GetColorU32(o.hot ? IM_COL32(42, 20, 4, 255) : sStone ? IM_COL32(255, 192, 106, 255) : IM_COL32(255, 222, 130, 255)); }
static ImFont *face() { return Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont(); }
static void middle(const Box &o, float x0, float x1, const char *s) {
    float fs = ImGui::GetFontSize() * 1.08f;
    ImVec2 ts = face()->CalcTextSizeA(fs, FLT_MAX, 0.0f, s);
    if (ts.x > x1 - x0) { fs *= ImMax(0.6f, (x1 - x0) / ts.x); ts = face()->CalcTextSizeA(fs, FLT_MAX, 0.0f, s); }
    ImGui::GetWindowDrawList()->AddText(face(), fs, ImVec2((x0 + x1 - ts.x) * 0.5f, (o.a.y + o.b.y - fs) * 0.5f), ink(o), s);
}

static bool Checkbox(const char *label, bool *v) {
    if (!sOn) return ImGui::Checkbox(Port_Pt(label), v);
    float f = ImGui::GetFontSize(), w = f * 2.7f, h = f * 1.25f;
    Box o = line(label, w, *v ? 1 : 0);
    int d = side(o);
    bool changed = o.press || (d != 0 && *v != (d > 0));
    if (changed) {
        *v = !*v;
        sCommit = true;
        sound(1);
    }
    ImGui::PushID(label);
    float *at = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("sw"), *v ? 1.0f : 0.0f);
    ImGui::PopID();
    *at += ((*v ? 1.0f : 0.0f) - *at) * ImSaturate(ImGui::GetIO().DeltaTime * 14.0f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float cy = (o.a.y + o.b.y) * 0.5f, r = h * 0.5f;
    dl->AddRectFilled(ImVec2(o.x1 - w, cy - r), ImVec2(o.x1, cy + r), ImGui::GetColorU32(IM_COL32((int)(20 + 24 * *at), (int)(12 + 140 * *at), (int)(40 + 52 * *at), 235)), sStone ? 5.0f : r);
    float kx = o.x1 - w + r + (w - 2.0f * r) * *at;
    if (*at > 0.05f) dl->AddCircleFilled(ImVec2(kx, cy), r * 1.05f, ImGui::GetColorU32(IM_COL32(120, 255, 170, (int)(70 * *at))));
    dl->AddCircleFilled(ImVec2(kx, cy), r * 0.76f, ImGui::GetColorU32(*v ? IM_COL32(236, 255, 242, 255) : IM_COL32(160, 148, 198, 255)));
    return changed;
}

// something to do: its name on the left; on the right how it stands, `part` (0..1) of it filled. The classic window has
// a button, with `act` in place of its name (NULL: its name), and beside it how it stands, unless that is what it does.
static bool Button(const char *label, const char *state, float part = -1.0f, const char *act = NULL, bool aside = true) {
    if (!sOn) {
        const RowText *t = find(label);
        char id[192];
        SDL_snprintf(id, sizeof(id), "%s###%s", act != NULL ? act : Port_L(t != NULL ? t->es : label, label), label);
        bool hit = ImGui::Button(id);
        if (aside) {
            ImGui::SameLine();
            ImGui::TextUnformatted(state);
        }
        return hit;
    }
    float f = ImGui::GetFontSize(), w = f * 13.0f, avail = ImGui::GetContentRegionAvail().x;
    if (w > avail * 0.5f) w = avail * 0.5f;
    Box o = line(label, w, -1);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float cy = (o.a.y + o.b.y) * 0.5f, h = f * 1.5f, round = sStone ? 3.0f : h * 0.5f;
    ImVec2 a(o.a.x, cy - h * 0.5f), b(o.x1, cy + h * 0.5f);
    ImVec4 col = ImGui::ColorConvertU32ToFloat4(ink(o));
    dl->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(col.x, col.y, col.z, o.hot ? 0.16f : 0.12f)), round);
    if (part >= 0.0f) {
        dl->PushClipRect(a, ImVec2(a.x + (b.x - a.x) * ImSaturate(part), b.y), true);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(col.x, col.y, col.z, 0.34f)), round);
        dl->PopClipRect();
    }
    dl->AddRect(a, b, ImGui::GetColorU32(ImVec4(col.x, col.y, col.z, 0.75f)), round, 0, ImMax(1.0f, f * 0.07f));
    middle(o, a.x + f * 0.5f, b.x - f * 0.5f, state);
    if (o.press) sound(1);
    return o.press;
}

static bool SliderInt(const char *label, int *v, int lo, int hi, const char *fmt = "%d", ImGuiSliderFlags flags = 0) {
    if (!sOn) return ImGui::SliderInt(Port_Pt(label), v, lo, hi, fmt, flags);
    static ImGuiID edited;
    float f = ImGui::GetFontSize(), w = f * 15.5f, valW = f * 3.6f;
    float avail = ImGui::GetContentRegionAvail().x;
    if (w > avail * 0.56f) w = avail * 0.56f;
    Box o = line(label, w, -1);
    float tx0 = o.a.x, tx1 = o.x1 - valW, cy = (o.a.y + o.b.y) * 0.5f;
    bool held = ImGui::IsItemActive() && ImGui::IsMouseDown(0) && ImGui::GetIO().MouseClickedPos[0].x >= tx0 - f, changed = false;
    int was = *v, step = hi - lo >= 100 ? 5 : 1, d = side(o);
    if (held && tx1 > tx0) {
        float p = ImSaturate((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0));
        *v = lo + (int)floorf(p * (float)(hi - lo) + 0.5f);
        if (*v != was) edited = o.id;
    } else if (d != 0) {
        *v = ImClamp(*v + d * step, lo, hi);
    }
    sActive = held;
    changed = *v != was;
    if (changed) {
        static double said;
        if (ImGui::GetTime() - said > 0.07) { said = ImGui::GetTime(); sound(0); }
        if (!held) sCommit = true;
    }
    if (!held && edited == o.id && !ImGui::IsMouseDown(0)) { // (let go)
        edited = 0;
        sCommit = true;
    }
    ImGui::PushID(label);
    float now = hi > lo ? (float)(ImClamp(*v, lo, hi) - lo) / (float)(hi - lo) : 0.0f;
    float *at = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("sl"), now);
    ImGui::PopID();
    *at += (now - *at) * (held ? 1.0f : ImSaturate(ImGui::GetIO().DeltaTime * 18.0f));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float t = f * 0.3f, kx = tx0 + (tx1 - tx0) * *at;
    dl->AddRectFilled(ImVec2(tx0, cy - t), ImVec2(tx1, cy + t), ImGui::GetColorU32(IM_COL32(8, 4, 26, 190)), t);
    if (kx > tx0 + 2.0f) {
        int v0 = dl->VtxBuffer.Size;
        dl->AddRectFilled(ImVec2(tx0, cy - t), ImVec2(kx, cy + t), ImGui::GetColorU32(IM_COL32_WHITE), t);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, ImVec2(tx0, cy), ImVec2(tx1, cy), sStone ? IM_COL32(79, 143, 208, 255) : IM_COL32(141, 107, 255, 255), IM_COL32(255, 222, 130, 255));
    }
    if (o.hot) dl->AddCircleFilled(ImVec2(kx, cy), f * (held ? 0.95f : 0.75f), ImGui::GetColorU32(IM_COL32(255, 255, 255, 90)));
    dl->AddCircleFilled(ImVec2(kx, cy), f * 0.5f, ImGui::GetColorU32(IM_COL32_WHITE));
    char s[64];
    SDL_snprintf(s, sizeof(s), fmt, *v);
    middle(o, tx1 + f * 0.8f, o.x1, s);
    return changed;
}

static bool Combo(const char *label, int *v, const char *const items[], int n) {
    if (!sOn) return ImGui::Combo(Port_Pt(label), v, items, n);
    float f = ImGui::GetFontSize(), w = f * 14.0f, avail = ImGui::GetContentRegionAvail().x;
    if (w > avail * 0.52f) w = avail * 0.52f;
    Box o = line(label, w, -1);
    int d = side(o), was = *v;
    float ax = f * 1.5f;
    if (o.press && n > 0) d = ImGui::GetIO().MouseReleased[0] && ImGui::GetIO().MousePos.x >= o.a.x && ImGui::GetIO().MousePos.x < o.a.x + ax * 1.4f ? -1 : 1;
    if (d != 0 && n > 0) *v = ((*v + d) % n + n) % n;
    bool changed = *v != was;
    if (changed) {
        sCommit = true;
        sound(1);
    }
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float cy = (o.a.y + o.b.y) * 0.5f, s = f * 0.3f, b = o.hot && Port_Setting("net_menu_fx", 0) != 2 ? sinf((float)ImGui::GetTime() * 6.0f) * f * 0.12f : 0.0f;
    ImU32 c = ink(o);
    dl->AddTriangleFilled(ImVec2(o.a.x + ax * 0.4f - s - b, cy), ImVec2(o.a.x + ax * 0.4f + s - b, cy - s * 1.4f), ImVec2(o.a.x + ax * 0.4f + s - b, cy + s * 1.4f), c);
    dl->AddTriangleFilled(ImVec2(o.x1 - ax * 0.4f + s + b, cy), ImVec2(o.x1 - ax * 0.4f - s + b, cy + s * 1.4f), ImVec2(o.x1 - ax * 0.4f - s + b, cy - s * 1.4f), c);
    middle(o, o.a.x + ax, o.x1 - ax, *v >= 0 && *v < n ? tr(items[*v]) : "");
    return changed;
}

// a list of its own lines (Selectable, between this and ImGui::EndCombo): opened from its row
static bool BeginCombo(const char *label, const char *preview) {
    if (!sOn) return ImGui::BeginCombo(Port_Pt(label), preview);
    float f = ImGui::GetFontSize(), w = f * 15.0f, avail = ImGui::GetContentRegionAvail().x;
    if (w > avail * 0.56f) w = avail * 0.56f;
    Box o = line(label, w, -1);
    ImGui::PushID(label);
    ImGuiID pop = ImGui::GetID("##list");
    if (o.press || side(o) != 0) {
        sound(1);
        ImGui::OpenPopupEx(pop, ImGuiPopupFlags_None);
    }
    middle(o, o.a.x, o.x1 - f * 1.4f, tr(preview));
    ImGui::PopID();
    float cy = (o.a.y + o.b.y) * 0.5f, s = f * 0.3f;
    ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(o.x1 - s * 3.4f, cy - s * 0.8f), ImVec2(o.x1 - s, cy - s * 0.8f), ImVec2(o.x1 - s * 2.2f, cy + s), ink(o));
    if (!ImGui::IsPopupOpen(pop, ImGuiPopupFlags_None)) return false;
    return ImGui::BeginComboPopup(pop, ImRect(o.a, ImVec2(o.x1, o.b.y)), ImGuiComboFlags_None);
}

static void Tip(const char *fmt, ...) IM_FMTARGS(1);
static void Tip(const char *fmt, ...) { // (the row's help is in the panel beside it)
    va_list args;
    if (sOn && sAny && spanish()) return;
    va_start(args, fmt);
    ImGui::SetItemTooltipV(Port_Pt(fmt), args);
    va_end(args);
}
static bool Edited() { return sOn && sAny ? sCommit : ImGui::IsItemDeactivatedAfterEdit(); }
static bool Held() { return sOn && sAny ? sActive : ImGui::IsItemActive(); }
static void SameLine() { if (!sOn) ImGui::SameLine(); }                 // (after a row there is no room beside it)
static void Aside(const char *s) { if (!sOn) { ImGui::SameLine(); ImGui::TextDisabled("%s", s); } }
static void Wrapped(const char *s) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(sOn ? ImGuiCol_TextDisabled : ImGuiCol_Text)); ImGui::TextWrapped("%s", tr(s)); ImGui::PopStyleColor(); }
} // namespace Row
