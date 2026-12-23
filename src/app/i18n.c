/*
 * gtetrinet-ng — UI translations.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "i18n.h"
#include "tn_protocol.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

static enum gtn_lang current = GTN_LANG_EN;

/* {English, Deutsch, Français, Español, 简体中文, Русский}. test_i18n draws every screen at
 * 1280x800 in each language and fails on any cut text, so translations stay as short as English
 * where space is tight (STF/ZLN like LVL/LNS). French and Spanish use Latin-1 letters only (the
 * font has no œ); Cyrillic is the game's own 8x8 font, Chinese a GNU Unifont subset made from
 * this file by tools/gen-unifont-subset.py (test_i18n fails on a character without a glyph). */
static const char *const strings[][GTN_LANG_COUNT] = {
    /* title */
    {"Press A", "Mit A", "Appuie A", "Pulsa A", "按 A", "Жми A"},
    {"to join", "spielen", "pour jouer", "para jugar", "加入", "чтобы играть"},
    {"Keyboard", "Tastatur", "Clavier", "Teclado", "键盘", "Клавиатура"},
    {"No pad!", "Kein Pad!", "Pas de pad!", "¡Sin mando!", "无手柄！", "Нет пада!"},
    {"Gamepad", "Gamepad", "Manette", "Mando", "手柄", "Геймпад"},
    {"Computer", "Computer", "Ordinateur", "Ordenador", "电脑", "Компьютер"},
    {"TetriNET for up to 12 players - version %s", "TetriNET für bis zu 12 Spieler - Version %s",
     "TetriNET jusqu'à 12 joueurs - version %s", "TetriNET para hasta 12 jugadores - versión %s", "TetriNET，最多 12 名玩家 - 版本 %s", "TetriNET до 12 игроков - версия %s"},
    {"Play here (everyone on this screen)", "Hier spielen (alle an diesem Bildschirm)",
     "Jouer ici (tout le monde sur cet écran)", "Jugar aquí (todos en esta pantalla)", "在这里玩（所有人共用此屏幕）", "Играть здесь (все у этого экрана)"},
    {"Play online", "Online spielen", "Jouer en ligne", "Jugar en línea", "在线游戏", "Играть онлайн"},
    {"What's new", "Neuigkeiten", "Nouveautés", "Novedades", "更新内容", "Что нового"},
    /* Warpzone */
    {"Play over Warpzone", "Mit Warpzone spielen",
     "Jouer via Warpzone", "Jugar por Warpzone", "通过 Warpzone 游戏", "Играть через Warpzone"},
    {"Connecting to Warpzone...", "Verbinde mit Warpzone...",
     "Connexion à Warpzone...", "Conectando con Warpzone...", "正在连接 Warpzone...", "Подключение к Warpzone..."},
    {"Signing up on Warpzone as %s...", "Anmeldung bei Warpzone als %s ...",
     "Inscription sur Warpzone comme %s...", "Registrándote en Warpzone como %s...", "正在以 %s 注册 Warpzone...", "Регистрация в Warpzone как %s..."},
    {"Signed in to Warpzone as %s", "Bei Warpzone angemeldet als %s",
     "Connecté à Warpzone comme %s", "Conectado a Warpzone como %s", "已以 %s 登录 Warpzone", "Вход в Warpzone как %s"},
    {"Warpzone cannot be reached right now", "Warpzone ist gerade nicht erreichbar",
     "Warpzone est injoignable pour le moment", "Ahora no se puede llegar a Warpzone", "现在无法连接 Warpzone", "Warpzone сейчас недоступен"},
    {"Open a room here", "Hier einen Raum öffnen",
     "Ouvrir une salle ici", "Abrir una sala aquí", "在这里开房间", "Открыть комнату здесь"},
    {"Join with a code...", "Mit Code beitreten...",
     "Rejoindre avec un code...", "Unirse con un código...", "用代码加入...", "Войти по коду..."},
    {"No open rooms right now: open one, others see it here", "Gerade keine offenen Räume: öffne einen, andere sehen ihn hier",
     "Aucune salle ouverte: ouvres-en une, les autres la verront ici", "Ahora no hay salas abiertas: abre una, los demás la verán aquí", "现在没有开放的房间：开一个，别人会在这里看到", "Сейчас нет открытых комнат: открой свою, другие увидят её здесь"},
    {"Linux, Windows, Steam Deck and Android play together; no ports to open.", "Linux, Windows, Steam Deck und Android spielen zusammen; keine Ports nötig.",
     "Linux, Windows, Steam Deck et Android jouent ensemble; aucun port à ouvrir.", "Linux, Windows, Steam Deck y Android juegan juntos; sin abrir puertos.", "Linux、Windows、Steam Deck 和 Android 一起玩；无需开放端口。", "Linux, Windows, Steam Deck и Android играют вместе; порты открывать не нужно."},
    {"Everybody who joined on this screen plays, each as their own player.", "Alle, die hier beigetreten sind, spielen mit, jeder als eigener Spieler.",
     "Tous ceux qui ont rejoint sur cet écran jouent, chacun comme joueur.", "Todos los que se unieron en esta pantalla juegan, cada uno como jugador.", "在此屏幕加入的每个人都参加，各自作为独立玩家。", "Все, кто присоединился у этого экрана, играют, каждый сам за себя."},
    {"Up/Down: choose   A/Enter: open or join   X/S: ask again   B/Esc: back", "Auf/Ab: wählen   A/Enter: öffnen/beitreten   X/S: neu fragen   B/Esc: zurück",
     "Haut/Bas: choisir   A/Entrée: ouvrir/rejoindre   X/S: redemander   B/Échap: retour", "Arriba/Abajo: elegir   A/Intro: abrir o unirse   X/S: preguntar   B/Esc: atrás", "上/下: 选择   A/Enter: 开房或加入   X/S: 刷新   B/Esc: 返回", "Вверх/Вниз: выбор   A/Enter: открыть/войти   X/S: обновить   B/Esc: назад"},
    {"The code of the room (the host sees it in the lobby)", "Der Code des Raums (der Gastgeber sieht ihn in der Lobby)",
     "Le code de la salle (l'hôte le voit dans le salon)", "El código de la sala (el anfitrión lo ve en el lobby)", "房间代码（房主在大厅里能看到）", "Код комнаты (хозяин видит его в лобби)"},
    {"D-pad/A: type   X: delete   Start/GO/Enter: join   B/Esc: back", "Steuerkreuz/A: tippen   X: löschen   Start/GO/Enter: beitreten   B/Esc: zurück",
     "Croix/A: taper   X: effacer   Start/GO/Entrée: rejoindre   B/Échap: retour", "Cruceta/A: escribir   X: borrar   Start/GO/Intro: unirse   B/Esc: atrás", "方向键/A: 输入   X: 删除   Start/GO/Enter: 加入   B/Esc: 返回", "Крестовина/A: ввод   X: стереть   Start/GO/Enter: войти   B/Esc: назад"},
    {"Opening a Warpzone room...", "Öffne einen Warpzone-Raum...",
     "Ouverture d'une salle Warpzone...", "Abriendo una sala de Warpzone...", "正在开 Warpzone 房间...", "Открываю комнату Warpzone..."},
    {"Joining...", "Trete bei...", "Connexion...", "Uniéndose...", "正在加入...", "Вхожу..."},
    {"Waiting for the host to let you in...", "Warte, bis der Gastgeber dich hereinlässt...",
     "L'hôte doit te laisser entrer...", "Esperando a que el anfitrión te deje entrar...", "等待房主让你进入...", "Ждём, пока хозяин впустит тебя..."},
    {"The host did not let you in", "Der Gastgeber hat dich nicht hereingelassen",
     "L'hôte ne t'a pas laissé entrer", "El anfitrión no te dejó entrar", "房主没有让你进入", "Хозяин не впустил тебя"},
    {"%s joined over Warpzone", "%s ist über Warpzone beigetreten",
     "%s a rejoint via Warpzone", "%s se unió por Warpzone", "%s 通过 Warpzone 加入了", "%s вошёл через Warpzone"},
    {"The host left the Warpzone room", "Der Gastgeber hat den Warpzone-Raum verlassen",
     "L'hôte a quitté la salle Warpzone", "El anfitrión dejó la sala de Warpzone", "房主离开了 Warpzone 房间", "Хозяин покинул комнату Warpzone"},
    {"The host closed the Warpzone room", "Der Gastgeber hat den Warpzone-Raum geschlossen",
     "L'hôte a fermé la salle Warpzone", "El anfitrión cerró la sala de Warpzone", "房主关闭了 Warpzone 房间", "Хозяин закрыл комнату Warpzone"},
    {"Could not join: %s", "Beitreten ging nicht: %s",
     "Impossible de rejoindre: %s", "No se pudo unir: %s", "无法加入：%s", "Не удалось войти: %s"},
    {"Warpzone: %s", "Warpzone: %s", "Warpzone: %s", "Warpzone: %s", "Warpzone：%s", "Warpzone: %s"},
    {"Warpzone room open - code %s - others join it from Play over Warpzone", "Warpzone-Raum offen - Code %s - andere treten über \"Mit Warpzone spielen\" bei",
     "Salle Warpzone ouverte - code %s - on la rejoint via Jouer via Warpzone", "Sala de Warpzone abierta - código %s - se entra desde Jugar por Warpzone", "Warpzone 房间已开 - 代码 %s - 别人从“通过 Warpzone 游戏”加入", "Комната Warpzone открыта - код %s - вход через Играть через Warpzone"},
    {"Warpzone room open - others join it from Play over Warpzone", "Warpzone-Raum offen - andere treten über \"Mit Warpzone spielen\" bei",
     "Salle Warpzone ouverte - on la rejoint via Jouer via Warpzone", "Sala de Warpzone abierta - se entra desde Jugar por Warpzone", "Warpzone 房间已开 - 别人从“通过 Warpzone 游戏”加入", "Комната Warpzone открыта - вход через Играть через Warpzone"},
    {"Over Warpzone: %s%s", "Mit Warpzone: %s%s",
     "Via Warpzone: %s%s", "Por Warpzone: %s%s", "通过 Warpzone：%s%s", "Через Warpzone: %s%s"},
    {" (relayed)", " (über Relay)", " (relayé)", " (con relay)", "（中继）", " (через релей)"},
    {"Quit", "Beenden", "Quitter", "Salir", "退出", "Выход"},
    {"Everyone who wants to play: press A on your controller (or Enter)", "Wer mitspielen will: A am Controller drücken (oder Enter)",
     "Qui veut jouer: appuie A sur sa manette (ou Entrée)", "Quien quiera jugar: pulsa A en tu mando (o Intro)", "想玩的人：在手柄上按 A（或 Enter）", "Кто хочет играть: нажми A на геймпаде (или Enter)"},
    {"A/Enter: join / choose   B: leave   Up/Down: menu   X/S: options", "A/Enter: beitreten/wählen   B: gehen   Hoch/Runter: Menü   X/S: Optionen",
     "A/Entrée: rejoindre/choisir   B: partir   Haut/Bas: menu   X/S: options", "A/Intro: unirse/elegir   B: salir   Arriba/Abajo: menú   X/S: opciones", "A/Enter: 加入/选择   B: 离开   上/下: 菜单   X/S: 选项", "A/Enter: войти/выбрать   B: уйти   Вверх/Вниз: меню   X/S: настройки"},
    {"Your name: press Y on your controller (or N on the keyboard)", "Dein Name: Y am Controller drücken (oder N auf der Tastatur)",
     "Ton nom: appuie Y sur ta manette (ou N au clavier)", "Tu nombre: pulsa Y en tu mando (o N en el teclado)", "你的名字：在手柄上按 Y（或键盘上按 N）", "Твоё имя: нажми Y на геймпаде (или N на клавиатуре)"},
    /* names */
    {"Name for P%d", "Name für P%d", "Nom de J%d", "Nombre de J%d", "P%d 的名字", "Имя для P%d"},
    {"Everyone sees it, online too. One word, at most 15 characters.", "Alle sehen ihn, auch online. Ein Wort, höchstens 15 Zeichen.",
     "Tout le monde le voit, en ligne aussi. Un mot, 15 caractères au plus.", "Todos lo ven, también en línea. Una palabra, 15 caracteres como mucho.", "所有人都能看到，在线也是。一个词，最多 15 个字符。", "Его видят все, и онлайн тоже. Одно слово, не больше 15 символов."},
    {"Saved for this seat; the next game uses it.", "Gespeichert für diesen Platz; gilt ab dem nächsten Spiel.",
     "Gardé pour cette place; la prochaine partie l'utilise.", "Guardado para este puesto; la próxima partida lo usa.", "已为此座位保存；下一局开始使用。", "Сохранено для этого места; действует со следующей игры."},
    {"D-pad/A: type   X: delete   Y: Aa   Start: save   B: back", "Kreuz/A: tippen   X: löschen   Y: Aa   Start: speichern   B: zurück",
     "Croix/A: taper   X: effacer   Y: Aa   Start: garder   B: retour", "Cruceta/A: escribir   X: borrar   Y: Aa   Start: guardar   B: atrás", "方向键/A: 输入   X: 删除   Y: Aa   Start: 保存   B: 返回", "Крест/A: ввод   X: стереть   Y: Aa   Start: сохранить   B: назад"},
    {"A name needs at least one letter or digit", "Ein Name braucht mindestens einen Buchstaben oder eine Ziffer",
     "Un nom demande au moins une lettre ou un chiffre", "Un nombre necesita al menos una letra o un número", "名字至少需要一个字母或数字", "В имени нужна хотя бы одна буква или цифра"},
    {"%s is already playing here", "%s spielt hier schon mit",
     "%s joue déjà ici", "%s ya está jugando aquí", "%s 已经在这里玩了", "%s уже играет здесь"},
    {"The name works for this run, but could not be saved", "Der Name gilt jetzt, konnte aber nicht gespeichert werden",
     "Le nom vaut pour cette session, mais n'a pas pu être enregistré", "El nombre vale para esta sesión, pero no se pudo guardar", "名字本次有效，但无法保存", "Имя действует сейчас, но сохранить его не удалось"},
    /* options */
    {"Options", "Optionen", "Options", "Opciones", "选项", "Настройки"},
    {"Movement repeat", "Bewegungswiederholung",
     "Répétition des mouvements", "Repetición de movimiento", "移动重复", "Повтор движения"},
    {"Holding Left/Right moves repeatedly after a short delay.", "Links/Rechts halten bewegt nach kurzer Pause wiederholt.",
     "Tenir Gauche/Droite répète le mouvement après un court délai.", "Mantener Izquierda/Derecha repite el movimiento tras una pausa.", "按住左/右，短暂延迟后会连续移动。", "Если держать Влево/Вправо, фигура движется дальше после паузы."},
    {"First repeat: %d ms   Next repeats: every %d ms", "Erste Wiederholung: %d ms   Danach: alle %d ms",
     "Première répétition: %d ms   Ensuite: toutes les %d ms", "Primera repetición: %d ms   Luego: cada %d ms", "首次重复：%d 毫秒   之后：每 %d 毫秒", "Первый повтор: %d мс   Далее: каждые %d мс"},
    {"Normal", "Normal", "Normal", "Normal", "普通", "Обычный"},
    {"Relaxed", "Gemütlich", "Détendu", "Tranquilo", "放松", "Спокойный"},
    {"Easy", "Leicht", "Facile", "Fácil", "简单", "Лёгкий"},
    {"Hard", "Schwer", "Difficile", "Difícil", "困难", "Сложный"},
    {"Beginner", "Anfänger", "Débutant", "Principiante", "新手", "Новичок"},
    {"Skilled", "Geübt", "Confirmé", "Hábil", "熟练", "Опытный"},
    {"Expert", "Experte", "Expert", "Experto", "专家", "Эксперт"},
    {"Fast", "Schnell", "Rapide", "Rápido", "快速", "Быстрый"},
    {"Language", "Sprache", "Langue", "Idioma", "语言", "Язык"},
    {"Automatic (%s)", "Automatisch (%s)",
     "Automatique (%s)", "Automático (%s)", "自动（%s）", "Автоматически (%s)"},
    {"Saved for all local players, keyboard and controllers.", "Gespeichert für alle Spieler hier, Tastatur und Controller.",
     "Enregistré pour tous les joueurs ici, clavier et manettes.", "Guardado para todos los jugadores aquí, teclado y mandos.", "为这里所有玩家保存，键盘和手柄都适用。", "Сохранено для всех игроков здесь, клавиатуры и геймпадов."},
    {"Up/Down: choose   Left/Right/A: change   Y: default   B/Esc/Start: back", "Hoch/Runter: wählen   Links/Rechts/A: ändern   Y: Standard   B/Start: zurück",
     "Haut/Bas: choisir   Gauche/Droite/A: changer   Y: défaut   B/Échap/Start: retour", "Arriba/Abajo: elegir   Izq/Der/A: cambiar   Y: por defecto   B/Esc/Start: atrás", "上/下: 选择   左/右/A: 更改   Y: 默认   B/Esc/Start: 返回", "Вверх/Вниз: выбор   Влево/Вправо/A: менять   Y: стандарт   B/Esc/Start: назад"},
    {"Movement repeat works for this run, but could not be saved", "Bewegungswiederholung gilt jetzt, konnte aber nicht gespeichert werden",
     "La répétition vaut pour cette session, mais n'a pas pu être enregistrée", "La repetición vale para esta sesión, pero no se pudo guardar", "移动重复本次有效，但无法保存", "Повтор действует сейчас, но сохранить его не удалось"},
    {"The language works for this run, but could not be saved", "Die Sprache gilt jetzt, konnte aber nicht gespeichert werden",
     "La langue vaut pour cette session, mais n'a pas pu être enregistrée", "El idioma vale para esta sesión, pero no se pudo guardar", "语言本次有效，但无法保存", "Язык действует сейчас, но сохранить его не удалось"},
    {"Controller buttons", "Controller-Tasten",
     "Boutons de la manette", "Botones del mando", "手柄按键", "Кнопки геймпада"},
    {"Standard", "Standard", "Standard", "Estándar", "标准", "Стандарт"},
    {"Custom", "Eigene", "Perso", "Propia", "自定义", "Свои"},
    {"Sound effects", "Soundeffekte", "Effets sonores", "Efectos de sonido", "音效", "Звуковые эффекты"},
    {"Controller rumble", "Controller-Vibration",
     "Vibration des manettes", "Vibración del mando", "手柄震动", "Вибрация геймпада"},
    {"Off", "Aus", "Non", "No", "关", "Выкл"},
    {"On", "An", "Oui", "Sí", "开", "Вкл"},
    {"Quiet", "Leise", "Doux", "Bajo", "小", "Тихо"},
    {"Loud", "Laut", "Fort", "Alto", "大", "Громко"},
    {"Sound works for this run, but could not be saved", "Der Ton gilt jetzt, konnte aber nicht gespeichert werden",
     "Le son vaut pour cette session, mais n'a pas pu être enregistré", "El sonido vale para esta sesión, pero no se pudo guardar", "声音本次有效，但无法保存", "Звук действует сейчас, но сохранить его не удалось"},
    {"Rumble works for this run, but could not be saved", "Die Vibration gilt jetzt, konnte aber nicht gespeichert werden",
     "La vibration vaut pour cette session, mais n'a pas pu être enregistrée", "La vibración vale para esta sesión, pero no se pudo guardar", "震动本次有效，但无法保存", "Вибрация действует сейчас, но сохранить её не удалось"},
    {"The controller buttons work for this run, but could not be saved", "Die Controller-Tasten gelten jetzt, konnten aber nicht gespeichert werden",
     "Les boutons valent pour cette session, mais n'ont pas pu être enregistrés", "Los botones valen para esta sesión, pero no se pudieron guardar", "手柄按键本次有效，但无法保存", "Кнопки действуют сейчас, но сохранить их не удалось"},
    {"Rotate clockwise", "Im Uhrzeigersinn drehen",
     "Tourner à droite", "Girar a la derecha", "顺时针旋转", "Поворот по часовой"},
    {"Rotate counterclockwise", "Gegen Uhrzeigersinn drehen",
     "Tourner à gauche", "Girar a la izquierda", "逆时针旋转", "Поворот против часовой"},
    {"Hard drop", "Fallen lassen", "Chute directe", "Caída directa", "直接落下", "Сбросить вниз"},
    {"Special on target", "Spezial aufs Ziel",
     "Spécial sur la cible", "Especial al objetivo", "对目标使用道具", "Спецблок на цель"},
    {"Special on yourself", "Spezial auf dich",
     "Spécial sur toi", "Especial a ti", "对自己使用道具", "Спецблок на себя"},
    {"Previous target", "Voriges Ziel", "Cible précédente", "Objetivo anterior", "上一个目标", "Предыдущая цель"},
    {"Next target", "Nächstes Ziel", "Cible suivante", "Objetivo siguiente", "下一个目标", "Следующая цель"},
    {"Discard special", "Spezial wegwerfen",
     "Jeter le spécial", "Tirar especial", "丢弃道具", "Выбросить спецблок"},
    {"In a game, for every controller. Left/Right/Down move, Start pauses.", "Im Spiel, für jeden Controller. Links/Rechts/Runter bewegen, Start pausiert.",
     "En jeu, pour chaque manette. Gauche/Droite/Bas bougent, Start met en pause.", "En partida, para cada mando. Izquierda/Derecha/Abajo mueven, Start pausa.", "游戏中，所有手柄通用。左/右/下移动，Start 暂停。", "В игре, для каждого геймпада. Влево/Вправо/Вниз двигают, Start - пауза."},
    {"Press the controller button for: %s", "Controller-Taste drücken für: %s",
     "Appuie le bouton de la manette pour: %s", "Pulsa el botón del mando para: %s", "请按手柄按键：%s", "Нажми кнопку геймпада для: %s"},
    {"A button that is taken swaps with the old one.", "Eine belegte Taste tauscht mit der alten.",
     "Un bouton déjà pris s'échange avec l'ancien.", "Un botón ya usado se intercambia con el anterior.", "已被占用的按键会与原来的交换。", "Занятая кнопка меняется местами со старой."},
    {"Press a button on the controller   Start or any key: cancel", "Taste am Controller drücken   Start oder Tastatur: abbrechen",
     "Appuie un bouton de la manette   Start ou une touche: annuler", "Pulsa un botón del mando   Start o una tecla: cancelar", "请按手柄上的按键   Start 或任意键: 取消", "Нажми кнопку на геймпаде   Start или клавиша: отмена"},
    {"Up/Down: choose   A: new button   Y: all standard   B/Start: back", "Hoch/Runter: wählen   A: neue Taste   Y: alle Standard   B/Start: zurück",
     "Haut/Bas: choisir   A: nouveau bouton   Y: tout standard   B/Start: retour", "Arriba/Abajo: elegir   A: nuevo botón   Y: todo estándar   B/Start: atrás", "上/下: 选择   A: 新按键   Y: 全部标准   B/Start: 返回", "Вверх/Вниз: выбор   A: новая кнопка   Y: все стандарт   B/Start: назад"},
    {"Servers you played on and public TetriNET servers, asked who is there right now", "Server, auf denen ihr gespielt habt, und öffentliche TetriNET-Server, gerade gefragt, wer da ist",
     "Serveurs où vous avez joué et serveurs TetriNET publics, avec qui y est maintenant", "Servidores donde jugasteis y servidores TetriNET públicos, con quién está ahora", "你们玩过的服务器和公共 TetriNET 服务器，正在询问谁在线", "Серверы, где вы играли, и публичные серверы TetriNET, кто там сейчас"},
    {"Type an address...", "Adresse eingeben ...",
     "Taper une adresse...", "Escribir una dirección...", "输入地址...", "Ввести адрес..."},
    {"public", "öffentlich", "public", "público", "公共", "публичный"},
    {"recent", "zuletzt", "récent", "reciente", "最近", "недавний"},
    {"asking...", "frage ...", "demande...", "preguntando...", "询问中...", "спрашиваю..."},
    {"not reachable", "nicht erreichbar", "injoignable", "inalcanzable", "无法连接", "недоступен"},
    {"online, %d ms", "online, %d ms", "en ligne, %d ms", "en línea, %d ms", "在线，%d 毫秒", "онлайн, %d мс"},
    {"%d playing, %d channels, %d ms", "%d spielen, %d Kanäle, %d ms",
     "%d joueurs, %d canaux, %d ms", "%d jugando, %d canales, %d ms", "%d 人在玩，%d 个频道，%d 毫秒", "%d играют, %d каналов, %d мс"},
    {"%d playing, one channel, %d ms", "%d spielen, ein Kanal, %d ms",
     "%d joueurs, un canal, %d ms", "%d jugando, un canal, %d ms", "%d 人在玩，一个频道，%d 毫秒", "%d играют, один канал, %d мс"},
    {"Server: %s", "Server: %s", "Serveur: %s", "Servidor: %s", "服务器：%s", "Сервер: %s"},
    {"no answer", "keine Antwort", "pas de réponse", "sin respuesta", "无应答", "нет ответа"},
    {"This server does not tell who is playing; connect to see.", "Dieser Server verrät nicht, wer spielt; verbinden, um es zu sehen.",
     "Ce serveur ne dit pas qui joue; connecte-toi pour voir.", "Este servidor no dice quién juega; conéctate para verlo.", "此服务器不告知谁在玩；连接后才能看到。", "Этот сервер не говорит, кто играет; подключись, чтобы увидеть."},
    {"Local players join the server's first channel.", "Die Spieler hier kommen in den ersten Kanal des Servers.",
     "Les joueurs d'ici rejoignent le premier canal du serveur.", "Los jugadores de aquí entran en el primer canal del servidor.", "本地玩家进入服务器的第一个频道。", "Игроки отсюда попадают в первый канал сервера."},
    {"Up/Down: choose   A/Enter: connect   X/S: ask again   Y/N: mode   B/Esc: back", "Hoch/Runter: wählen   A/Enter: verbinden   X/S: neu fragen   Y/N: Modus   B/Esc: zurück",
     "Haut/Bas: choisir   A/Entrée: connecter   X/S: redemander   Y/N: mode   B/Échap: retour", "Arriba/Abajo: elegir   A/Intro: conectar   X/S: preguntar   Y/N: modo   B/Esc: atrás", "上/下: 选择   A/Enter: 连接   X/S: 刷新   Y/N: 模式   B/Esc: 返回", "Вверх/Вниз: выбор   A/Enter: подключиться   X/S: обновить   Y/N: режим   B/Esc: назад"},
    /* online */
    {"Server address (TetriNET 1.13 or gtetrinet-ng-server)", "Serveradresse (TetriNET 1.13 oder gtetrinet-ng-server)",
     "Adresse du serveur (TetriNET 1.13 ou gtetrinet-ng-server)", "Dirección del servidor (TetriNET 1.13 o gtetrinet-ng-server)", "服务器地址（TetriNET 1.13 或 gtetrinet-ng-server）", "Адрес сервера (TetriNET 1.13 или gtetrinet-ng-server)"},
    {"DEL", "ENTF", "EFF", "BORR", "删除", "СТЕР"},
    {"GO", "LOS", "GO", "IR", "GO", "ОК"},
    {"Mode: %s (Y to change)", "Modus: %s (Y zum Ändern)",
     "Mode: %s (Y pour changer)", "Modo: %s (Y para cambiar)", "模式：%s（按 Y 更改）", "Режим: %s (Y - сменить)"},
    {"classic TetriNET", "klassisches TetriNET",
     "TetriNET classique", "TetriNET clásico", "经典 TetriNET", "классический TetriNET"},
    {"Everybody who joined plays on that server, each as their own player.", "Alle, die beigetreten sind, spielen dort, jeder als eigener Spieler.",
     "Tous ceux qui ont rejoint jouent sur ce serveur, chacun comme joueur.", "Todos los que se unieron juegan en ese servidor, cada uno como jugador.", "所有加入的人都在该服务器上玩，各自作为独立玩家。", "Все, кто присоединился, играют на этом сервере, каждый сам за себя."},
    {"D-pad/A: type   X: delete   Start/GO/Enter: connect   B/Esc: back", "Kreuz/A: tippen   X: löschen   Start/LOS/Enter: verbinden   B/Esc: zurück",
     "Croix/A: taper   X: effacer   Start/GO/Entrée: connecter   B/Échap: retour", "Cruceta/A: escribir   X: borrar   Start/IR/Intro: conectar   B/Esc: atrás", "方向键/A: 输入   X: 删除   Start/GO/Enter: 连接   B/Esc: 返回", "Крест/A: ввод   X: стереть   Start/ОК/Enter: подключиться   B/Esc: назад"},
    {"Connecting to %s ...", "Verbinde mit %s ...",
     "Connexion à %s ...", "Conectando con %s ...", "正在连接 %s ...", "Подключение к %s ..."},
    {"Looking up %s ...", "Suche %s ...",
     "Recherche de %s ...", "Buscando %s ...", "正在查找 %s ...", "Ищу %s ..."},
    {"the game on this machine", "dem Spiel auf diesem Gerät",
     "la partie sur cet appareil", "la partida en este equipo", "本机上的游戏", "игре на этом устройстве"},
    {"B: cancel", "B: abbrechen", "B: annuler", "B: cancelar", "B: 取消", "B: отмена"},
    /* lobby */
    {"Game on this machine (port %d) - others on your network can join it", "Spiel auf diesem Gerät (Port %d) - andere im Netzwerk können beitreten",
     "Partie sur cet appareil (port %d) - le réseau local peut la rejoindre", "Partida en este equipo (puerto %d) - otros en tu red pueden unirse", "本机上的游戏（端口 %d）- 局域网里的其他人可以加入", "Игра на этом устройстве (порт %d) - другие в сети могут войти"},
    {"Online: %s", "Online: %s", "En ligne: %s", "En línea: %s", "在线：%s", "Онлайн: %s"},
    {"Local game", "Lokales Spiel", "Partie locale", "Partida local", "本地游戏", "Локальная игра"},
    {"Online game", "Online-Spiel", "Partie en ligne", "Partida en línea", "在线游戏", "Онлайн-игра"},
    {"- free -", "- frei -", "- libre -", "- libre -", "- 空 -", "- свободно -"},
    {"moderator", "Moderator", "modérateur", "moderador", "主持人", "модератор"},
    {"%s wins!", "%s gewinnt!", "%s gagne!", "¡%s gana!", "%s 获胜！", "%s побеждает!"},
    {"Winners so far:", "Bisherige Gewinner:",
     "Gagnants jusqu'ici:", "Ganadores hasta ahora:", "目前的获胜者：", "Победители:"},
    {"Team ", "Team ", "Équipe ", "Equipo ", "队伍 ", "Команда "},
    {"Press Start or A to begin the game (%s is the moderator).", "Start oder A beginnt das Spiel (%s ist Moderator).",
     "Start ou A lance la partie (%s est le modérateur).", "Start o A empieza la partida (%s es el moderador).", "按 Start 或 A 开始游戏（%s 是主持人）。", "Start или A начинает игру (%s - модератор)."},
    {"Waiting for the moderator (%s) to start the game.", "Warte, bis der Moderator (%s) das Spiel startet.",
     "En attente du modérateur (%s) pour lancer la partie.", "Esperando a que el moderador (%s) empiece la partida.", "等待主持人（%s）开始游戏。", "Ждём, пока модератор (%s) начнёт игру."},
    {"Start/A: start   Y: team   B: leave/end   Back: news   New pad A: join", "Start/A: los   Y: Team   B: gehen/Ende   Back: News   Neues Pad A: beitreten",
     "Start/A: lancer   Y: équipe   B: partir/fin   Back: news   Nouveau pad A: rejoindre", "Start/A: empezar   Y: equipo   B: salir/fin   Back: noticias   Mando nuevo A: unirse", "Start/A: 开始   Y: 队伍   B: 离开/结束   Back: 新闻   新手柄按 A: 加入", "Start/A: начать   Y: команда   B: уйти/конец   Back: новости   Новый пад A: войти"},
    {"X/S: add computer player   LB/Q: remove one", "X/S: Computer dazu   LB/Q: einen weg",
     "X/S: ajouter un ordi   LB/Q: en retirer un", "X/S: añadir ordenador   LB/Q: quitar uno", "X/S: 添加电脑玩家   LB/Q: 移除一个", "X/S: добавить компьютер   LB/Q: убрать одного"},
    {"RB/E: computer strength: %s", "RB/E: Stärke der Computer: %s",
     "RB/E: force des ordinateurs: %s", "RB/E: nivel de los ordenadores: %s", "RB/E: 电脑强度：%s", "RB/E: сила компьютеров: %s"},
    {"Computer players can only join a game on this machine", "Computerspieler können nur bei einem Spiel auf diesem Gerät mitmachen",
     "Les ordinateurs ne jouent que dans une partie sur cet appareil", "Los ordenadores solo juegan en una partida de este equipo", "电脑玩家只能加入本机上的游戏", "Компьютеры играют только в игре на этом устройстве"},
    {"No computer players to remove", "Keine Computerspieler zum Entfernen",
     "Aucun ordinateur à retirer", "No hay ordenadores que quitar", "没有可移除的电脑玩家", "Нет компьютеров, которых можно убрать"},
    {"The strength works for this run, but could not be saved", "Die Stärke gilt jetzt, konnte aber nicht gespeichert werden",
     "La force vaut pour cette session, mais n'a pas pu être enregistrée", "El nivel vale para esta sesión, pero no se pudo guardar", "强度本次有效，但无法保存", "Сила действует сейчас, но сохранить её не удалось"},
    /* news */
    {"Up/Down: scroll   LB/RB: page   A/B: close", "Hoch/Runter: blättern   LB/RB: Seite   A/B: schließen",
     "Haut/Bas: défiler   LB/RB: page   A/B: fermer", "Arriba/Abajo: desplazar   LB/RB: página   A/B: cerrar", "上/下: 滚动   LB/RB: 翻页   A/B: 关闭", "Вверх/Вниз: листать   LB/RB: страница   A/B: закрыть"},
    {"The changelog could not be found next to the game.", "Die Änderungsliste wurde neben dem Spiel nicht gefunden.",
     "La liste des changements est introuvable à côté du jeu.", "No se encontró la lista de cambios junto al juego.", "在游戏旁边找不到更新日志。", "Список изменений не найден рядом с игрой."},
    {"(The changelog is only available in English.)", "(Die Änderungsliste gibt es nur auf Englisch.)",
     "(La liste des changements n'existe qu'en anglais.)", "(La lista de cambios solo está en inglés.)", "（更新日志只有英文版。）", "(Список изменений есть только на английском.)"},
    /* game */
    {"WINNER", "SIEGER", "GAGNANT", "GANADOR", "胜者", "ПОБЕДА"},
    {"OUT", "RAUS", "ÉLIMINÉ", "FUERA", "出局", "ВЫБЫЛ"},
    {"NEXT", "DANACH", "SUIVANT", "SIGUE", "下一个", "ДАЛЕЕ"},
    {"LVL %d", "STF %d", "NIV %d", "NIV %d", "级 %d", "УР %d"},
    {"LNS %d", "ZLN %d", "LGN %d", "LÍN %d", "行 %d", "ЛИН %d"},
    {"TARGET", "ZIEL", "CIBLE", "OBJETIVO", "目标", "ЦЕЛЬ"},
    {"yourself", "du selbst", "toi-même", "tú mismo", "你自己", "ты сам"},
    {"+HELP", "+HILFT", "+AIDE", "+AYUDA", "+有益", "+ПОМОЩЬ"},
    {"-HURT", "-SCHADET", "-NUIT", "-DAÑA", "-有害", "-ВРЕД"},
    {"?MIX", "?GEMISCHT", "?MIXTE", "?MIXTO", "?混合", "?СМЕСЬ"},
    {"?UNKNOWN", "?UNBEKANNT", "?INCONNU", "?DESCONOCIDO", "?未知", "?НЕИЗВЕСТНО"},
    {"+You", "+Dir", "+Toi", "+Tú", "+自己", "+Себе"},
    {"+Them", "+Ziel", "+Eux", "+Ellos", "+对方", "+Им"},
    {"-You", "-Dir", "-Toi", "-Tú", "-自己", "-Себе"},
    {"-Them", "-Ziel", "-Eux", "-Ellos", "-对方", "-Им"},
    {"?Self", "?Selbst", "?Soi", "?Tú", "?自己", "?Себе"},
    {"?Both", "?Beide", "?Tous", "?Ambos", "?双方", "?Обоим"},
    {"PAUSED", "PAUSE", "PAUSE", "PAUSA", "暂停", "ПАУЗА"},
    {"Start: continue   Back+Start: end the game", "Start: weiter   Back+Start: Spiel beenden",
     "Start: continuer   Back+Start: finir la partie", "Start: seguir   Back+Start: terminar la partida", "Start: 继续   Back+Start: 结束游戏", "Start: дальше   Back+Start: закончить игру"},
    /* status line */
    {"Controller of %s disconnected - press A on any controller to take over", "Controller von %s getrennt - A an einem Controller drücken übernimmt",
     "Manette de %s déconnectée - A sur une manette pour la reprendre", "Mando de %s desconectado - pulsa A en cualquier mando para tomarlo", "%s 的手柄已断开 - 在任意手柄上按 A 接管", "Геймпад %s отключён - нажми A на любом геймпаде, чтобы взять"},
    {"%s has a controller again", "%s hat wieder einen Controller",
     "%s a de nouveau une manette", "%s vuelve a tener mando", "%s 又有手柄了", "У %s снова есть геймпад"},
    {"Twelve players is the most that fit", "Mehr als zwölf Spieler passen nicht",
     "Douze joueurs au plus tiennent à l'écran", "Caben doce jugadores como mucho", "最多只能容纳十二名玩家", "Больше двенадцати игроков не помещается"},
    {"Could not start a game here: %s", "Konnte hier kein Spiel starten: %s",
     "Impossible de lancer une partie ici: %s", "No se pudo empezar una partida aquí: %s", "无法在这里开始游戏：%s", "Не удалось начать игру здесь: %s"},
    {"Enter a server address first", "Bitte zuerst eine Serveradresse eingeben",
     "Saisis d'abord l'adresse d'un serveur", "Primero escribe la dirección de un servidor", "请先输入服务器地址", "Сначала введи адрес сервера"},
    {"Only the moderator (the first player on the server) can start", "Nur der Moderator (erster Spieler auf dem Server) kann starten",
     "Seul le modérateur (le premier joueur du serveur) peut lancer", "Solo el moderador (el primer jugador del servidor) puede empezar", "只有主持人（服务器上的第一个玩家）可以开始", "Начать может только модератор (первый игрок на сервере)"},
    {"%s could not connect: %s", "%s konnte nicht verbinden: %s",
     "%s n'a pas pu se connecter: %s", "%s no pudo conectar: %s", "%s 无法连接：%s", "%s не смог подключиться: %s"},
    {"Disconnected", "Verbindung getrennt", "Déconnecté", "Desconectado", "已断开连接", "Отключено"},
    /* errors the core reports in its own words */
    {"connection closed", "Verbindung geschlossen",
     "connexion fermée", "conexión cerrada", "连接已关闭", "соединение закрыто"},
    {"disconnected", "getrennt", "déconnecté", "desconectado", "已断开", "отключено"},
    {"the server refused the connection", "der Server hat die Verbindung abgelehnt",
     "le serveur a refusé la connexion", "el servidor rechazó la conexión", "服务器拒绝了连接", "сервер отказал в соединении"},
    {"the server does not accept TetriFast - pick classic with Y", "der Server kennt kein TetriFast - mit Y klassisch wählen",
     "le serveur n'accepte pas TetriFast - choisis classique avec Y", "el servidor no acepta TetriFast - elige clásico con Y", "服务器不支持 TetriFast - 按 Y 选择经典", "сервер не принимает TetriFast - выбери классику кнопкой Y"},
    {"send buffer overflow", "Sendepuffer übergelaufen",
     "tampon d'envoi plein", "búfer de envío lleno", "发送缓冲区溢出", "буфер отправки переполнен"},
    {"message too long", "Nachricht zu lang",
     "message trop long", "mensaje demasiado largo", "消息太长", "сообщение слишком длинное"},
    {"The rules work for this run, but could not be saved", "Die Regeln gelten jetzt, konnten aber nicht gespeichert werden",
     "Les règles valent pour cette session, mais n'ont pas pu être enregistrées", "Las reglas valen para esta sesión, pero no se pudieron guardar", "规则本次有效，但无法保存", "Правила действуют сейчас, но сохранить их не удалось"},
    {"Hold piece", "Teil parken", "Réserve", "Reservar pieza", "暂存方块", "Запас фигуры"},
    {"Rules for games here", "Regeln für Spiele hier",
     "Règles des parties ici", "Reglas de las partidas aquí", "本机游戏规则", "Правила игр здесь"},
    {"TetriNET 2", "TetriNET 2", "TetriNET 2", "TetriNET 2", "TetriNET 2", "TetriNET 2"},
    {"Classic TetriNET", "Klassisches TetriNET",
     "TetriNET classique", "TetriNET clásico", "经典 TetriNET", "Классический TetriNET"},
    {"Block style", "Steine", "Style des blocs", "Estilo de bloques", "方块样式", "Стиль блоков"},
    {"Modern", "Modern", "Moderne", "Moderno", "现代", "Современный"},
    {"Original GTetrinet", "Original-GTetrinet",
     "GTetrinet original", "GTetrinet original", "原版 GTetrinet", "Оригинальный GTetrinet"},
    {"A: more block themes from Warpzone", "A: mehr Steine von Warpzone",
     "A: plus de styles de blocs sur Warpzone", "A: más estilos de bloques de Warpzone", "A: 从 Warpzone 获取更多方块样式", "A: больше стилей блоков с Warpzone"},
    {"Block themes", "Steine", "Styles de blocs", "Estilos de bloques", "方块样式", "Стили блоков"},
    {"Loading the theme catalog...", "Lade die Stein-Auswahl...",
     "Chargement du catalogue...", "Cargando el catálogo...", "正在加载样式目录...", "Загрузка каталога..."},
    {"The theme catalog could not be loaded", "Die Stein-Auswahl konnte nicht geladen werden",
     "Le catalogue n'a pas pu être chargé", "No se pudo cargar el catálogo", "无法加载样式目录", "Не удалось загрузить каталог"},
    {"No block themes in the catalog yet", "Noch keine Steine in der Auswahl",
     "Pas encore de styles de blocs dans le catalogue", "Todavía no hay estilos de bloques en el catálogo", "目录中还没有方块样式", "В каталоге пока нет стилей блоков"},
    {"Installing...", "Installiere...", "Installation...", "Instalando...", "正在安装...", "Установка..."},
    {"Removing...", "Entferne...", "Suppression...", "Quitando...", "正在移除...", "Удаление..."},
    {"Installed", "Installiert", "Installé", "Instalado", "已安装", "Установлен"},
    {"by %s", "von %s", "par %s", "de %s", "作者 %s", "автор %s"},
    {"A: try again   B/Esc: back", "A: nochmal versuchen   B/Esc: zurück",
     "A: réessayer   B/Échap: retour", "A: reintentar   B/Esc: atrás", "A: 重试   B/Esc: 返回", "A: ещё раз   B/Esc: назад"},
    {"Up/Down: choose   A: install or remove   B/Esc: back", "Auf/Ab: wählen   A: installieren oder entfernen   B/Esc: zurück",
     "Haut/Bas: choisir   A: installer ou retirer   B/Échap: retour", "Arriba/Abajo: elegir   A: instalar o quitar   B/Esc: atrás",
     "上/下: 选择   A: 安装或移除   B/Esc: 返回", "Вверх/Вниз: выбор   A: установить или удалить   B/Esc: назад"},
    {"The theme could not be installed or removed", "Die Steine konnten nicht installiert oder entfernt werden",
     "Le style n'a pas pu être installé ou retiré", "No se pudo instalar o quitar el estilo", "无法安装或移除该样式", "Не удалось установить или удалить стиль"},
    {"Original GTetrinet (small)", "Original-GTetrinet (klein)",
     "GTetrinet original (petit)", "GTetrinet original (pequeño)", "原版 GTetrinet（小）", "Оригинал GTetrinet (мелкий)"},
    {"The block style works for this run, but could not be saved", "Die Steine gelten jetzt, konnten aber nicht gespeichert werden",
     "Le style vaut pour cette session, mais n'a pas pu être enregistré", "El estilo vale para esta sesión, pero no se pudo guardar", "方块样式本次有效，但无法保存", "Стиль действует сейчас, но сохранить его не удалось"},
    {"Rules: TetriNET 2 (hold piece, 14 specials)", "Regeln: TetriNET 2 (Teil parken, 14 Specials)",
     "Règles: TetriNET 2 (réserve, 14 spéciaux)", "Reglas: TetriNET 2 (reserva, 14 especiales)", "规则：TetriNET 2（暂存方块，14 种道具）", "Правила: TetriNET 2 (запас фигуры, 14 спецблоков)"},
    {"Rules: Classic TetriNET", "Regeln: Klassisches TetriNET",
     "Règles: TetriNET classique", "Reglas: TetriNET clásico", "规则：经典 TetriNET", "Правила: классический TetriNET"},
    {"A special for every %d lines cleared", "Ein Special je %d abgeräumte Zeilen",
     "Un spécial toutes les %d lignes", "Un especial cada %d líneas", "每消除 %d 行得一个道具", "Спецблок за каждые %d линий"},
    {"No specials (pure)", "Keine Specials (pur)",
     "Sans spéciaux (pur)", "Sin especiales (puro)", "无道具（纯净）", "Без спецблоков (чисто)"},
    {"%d rows of garbage", "%d Reihen Müll",
     "%d rangées de déchets", "%d filas de basura", "%d 行垃圾", "%d рядов мусора"},
    {"Own piece mix", "Eigene Steinmischung",
     "Mélange de pièces perso", "Mezcla de piezas propia", "自定义方块组合", "Свой набор фигур"},
    {"%s, custom", "%s, angepasst", "%s, perso", "%s, propia", "%s，自定义", "%s, свои"},
    {"For games on this machine; online servers set their own.", "Für Spiele auf diesem Rechner; Online-Server haben eigene.",
     "Pour les parties sur cet appareil; les serveurs ont les leurs.", "Para partidas en este equipo; los servidores tienen las suyas.", "用于本机上的游戏；在线服务器有自己的规则。", "Для игр на этом устройстве; у онлайн-серверов свои."},
    {"Rule set", "Regelwerk", "Jeu de règles", "Reglas", "规则集", "Набор правил"},
    {"Specials", "Specials", "Spéciaux", "Especiales", "道具", "Спецблоки"},
    {"Off (pure)", "Aus (pur)", "Non (pur)", "No (puro)", "关（纯净）", "Выкл (чисто)"},
    {"Lines cleared per special", "Abgeräumte Zeilen pro Special",
     "Lignes par spécial", "Líneas por especial", "每个道具需消除行数", "Линий на спецблок"},
    {"Starting garbage", "Müll zu Beginn", "Déchets au départ", "Basura inicial", "初始垃圾", "Мусор в начале"},
    {"%d rows", "%d Reihen", "%d rangées", "%d filas", "%d 行", "%d рядов"},
    {"Pieces", "Steinarten", "Pièces", "Piezas", "方块", "Фигуры"},
    {"None", "Keiner", "Aucun", "Ninguna", "无", "Нет"},
    {"Classic mix", "Klassische Mischung",
     "Mélange classique", "Mezcla clásica", "经典组合", "Классический набор"},
    {"No S/Z pieces", "Ohne S- und Z-Steine",
     "Sans pièces S/Z", "Sin piezas S/Z", "没有 S/Z 方块", "Без фигур S/Z"},
    {"More long bars", "Mehr lange Balken",
     "Plus de barres", "Más barras largas", "更多长条", "Больше длинных палок"},
    {"The next game started here uses them.", "Das nächste Spiel hier nutzt sie.",
     "La prochaine partie lancée ici les utilise.", "La próxima partida empezada aquí las usa.", "在这里开始的下一局使用这些设置。", "Следующая игра здесь использует их."},
    {"HOLD", "PARKEN", "RÉSERVE", "RESERVA", "暂存", "ЗАПАС"},
    {"SHUFFLE", "MISCHEN", "MÉLANGER", "MEZCLAR", "打乱", "ПЕРЕМЕШ"},
    {"Shuffle specials", "Specials mischen", "Mélanger les spéciaux", "Mezclar especiales", "打乱道具", "Перемешать спецблоки"},
    {"Pause before the next piece", "Pause vor dem nächsten Stein",
     "Pause avant la pièce suivante", "Pausa antes de la siguiente pieza", "下一个方块前的停顿", "Пауза перед следующей фигурой"},
    {"Pause before the next piece: %s", "Pause vor dem nächsten Stein: %s",
     "Pause avant la pièce suivante: %s", "Pausa antes de la siguiente pieza: %s", "下一个方块前的停顿：%s", "Пауза перед следующей фигурой: %s"},
    {"Each player's own", "Wie jeder Spieler eingestellt hat",
     "Celle de chaque joueur", "La de cada jugador", "各玩家自己的设置", "У каждого своя"},
    {"No pause", "Keine Pause", "Sans pause", "Sin pausa", "无停顿", "Без паузы"},
    {"%d ms", "%d ms", "%d ms", "%d ms", "%d 毫秒", "%d мс"},
    {"The same for everybody here; other TetriNET clients keep their own.", "Für alle hier gleich; andere TetriNET-Programme behalten ihre eigene.",
     "La même pour tous ici; les autres clients TetriNET gardent la leur.", "Igual para todos aquí; otros clientes TetriNET mantienen la suya.", "这里所有人相同；其他 TetriNET 客户端保持自己的设置。", "Одинаково для всех здесь; другие клиенты TetriNET оставляют свою."},
    {"A: set how often each piece comes", "A: einstellen, wie oft jeder Stein kommt",
     "A: régler la fréquence de chaque pièce", "A: ajustar la frecuencia de cada pieza", "A：设置每种方块出现的频率", "A: настроить, как часто приходит каждая фигура"},
    {"More shares, more often: each piece gets its share of all pieces.", "Mehr Anteile, öfter: jeder Stein bekommt seinen Anteil an allen Steinen.",
     "Plus de parts, plus souvent: chaque pièce reçoit sa part de toutes les pièces.", "Más partes, más a menudo: cada pieza recibe su parte de todas.", "份数越多出现越多：每种方块按份数分配。", "Больше долей, чаще: каждая фигура получает свою долю."},
    {"Up/Down: choose   Left/Right: change   Y: all the same   B/Esc: back", "Hoch/Runter: wählen   Links/Rechts: ändern   Y: alle gleich   B: zurück",
     "Haut/Bas: choisir   Gauche/Droite: changer   Y: tous pareils   B/Échap: retour", "Arriba/Abajo: elegir   Izq/Der: cambiar   Y: todas iguales   B/Esc: atrás", "上/下: 选择   左/右: 更改   Y: 全部相同   B/Esc: 返回", "Вверх/Вниз: выбор   Влево/Вправо: менять   Y: все поровну   B/Esc: назад"},
    {"IMMUNE %d", "IMMUN %d", "IMMUN %d", "INMUNE %d", "免疫 %d", "ЩИТ %d"},
    {"MIXUP %d", "WIRR %d", "CONFUS %d", "LÍO %d", "混乱 %d", "ПУТАН %d"},
    {"DARK %d", "DUNKEL %d", "NOIR %d", "OSCURO %d", "黑暗 %d", "ТЬМА %d"},
    /* touch keys (phones): what each key does on this screen */
    {"USE", "NUTZEN", "UTILISER", "USAR", "使用", "ПРИМ"},
    {"SELF", "SELBST", "SOI", "A MÍ", "自己", "СЕБЕ"},
    {"SPECIAL", "SPEZIAL", "SPÉCIAL", "ESPECIAL", "道具", "СПЕЦ"},
    {"PAUSE", "PAUSE", "PAUSE", "PAUSA", "暂停", "ПАУЗА"},
    {"DISCARD", "WEGWERFEN", "JETER", "TIRAR", "丢弃", "ВЫБРОС"},
    {"END", "ENDE", "FIN", "FIN", "结束", "КОНЕЦ"},
    /* touch screens: the keys and rows are tapped */
    {"Tap a game to play; controllers join with A", "Tippe auf ein Spiel; Controller kommen mit A dazu",
     "Touche une partie; les manettes rejoignent avec A", "Toca una partida; los mandos se unen con A", "点一个游戏开始；手柄按 A 加入", "Нажми на игру; геймпады входят по A"},
    {"Your name: tap NAME", "Dein Name: auf NAME tippen",
     "Ton nom: touche NOM", "Tu nombre: toca NOMBRE", "你的名字：点 名字", "Твоё имя: нажми ИМЯ"},
    {"Computer strength: %s", "Stärke der Computer: %s",
     "Force des ordinateurs: %s", "Nivel de los ordenadores: %s", "电脑强度：%s", "Сила компьютеров: %s"},
    {"Tap START to begin the game (%s is the moderator).", "Tippe auf START, um das Spiel zu beginnen (%s moderiert).",
     "Touche START pour lancer la partie (%s est le modérateur).", "Toca START para empezar la partida (%s es el moderador).", "点 开始 来开始游戏（%s 是主持人）。", "Нажми СТАРТ, чтобы начать игру (%s - модератор)."},
    {"PAUSE: continue   END: end the game", "PAUSE: weiter   ENDE: Spiel beenden",
     "PAUSE: continuer   FIN: finir la partie", "PAUSA: seguir   FIN: terminar la partida", "暂停: 继续   结束: 结束游戏", "ПАУЗА: дальше   КОНЕЦ: закончить игру"},
    {"OK", "OK", "OK", "OK", "确定", "ОК"},
    {"JOIN", "MITSPIELEN", "JOUER", "JUGAR", "加入", "ИГРАТЬ"},
    {"LEAVE", "GEHEN", "PARTIR", "SALIR", "离开", "УЙТИ"},
    {"OPTIONS", "OPTIONEN", "OPTIONS", "OPCIONES", "选项", "НАСТРОЙКИ"},
    {"NAME", "NAME", "NOM", "NOMBRE", "名字", "ИМЯ"},
    {"CONNECT", "VERBINDEN", "CONNECTER", "CONECTAR", "连接", "ПОДКЛЮЧИТЬ"},
    {"BACK", "ZURÜCK", "RETOUR", "ATRÁS", "返回", "НАЗАД"},
    {"REFRESH", "NEU LADEN", "ACTUALISER", "ACTUALIZAR", "刷新", "ОБНОВИТЬ"},
    {"MODE", "MODUS", "MODE", "MODO", "模式", "РЕЖИМ"},
    {"TYPE", "TIPPEN", "TAPER", "ESCRIBIR", "输入", "ВВОД"},
    {"DELETE", "LÖSCHEN", "EFFACER", "BORRAR", "删除", "СТЕРЕТЬ"},
    {"SAVE", "SPEICHERN", "GARDER", "GUARDAR", "保存", "СОХРАНИТЬ"},
    {"CANCEL", "ABBRECHEN", "ANNULER", "CANCELAR", "取消", "ОТМЕНА"},
    {"START", "START", "START", "START", "开始", "СТАРТ"},
    {"+BOT", "+BOT", "+BOT", "+BOT", "+电脑", "+БОТ"},
    {"TEAM", "TEAM", "ÉQUIPE", "EQUIPO", "队伍", "КОМАНДА"},
    {"-BOT", "-BOT", "-BOT", "-BOT", "-电脑", "-БОТ"},
    {"BOT LEVEL", "BOT-STUFE", "NIVEAU BOT", "NIVEL BOT", "电脑等级", "СИЛА БОТОВ"},
    {"NEWS", "NEUES", "NEWS", "NOTICIAS", "新闻", "НОВОСТИ"},
    {"CLOSE", "SCHLIESSEN", "FERMER", "CERRAR", "关闭", "ЗАКРЫТЬ"},
    {"PAGE UP", "SEITE HOCH", "PAGE PRÉC.", "RE PÁG", "上一页", "СТР ВВЕРХ"},
    {"PAGE DOWN", "SEITE RUNTER", "PAGE SUIV.", "AV PÁG", "下一页", "СТР ВНИЗ"},
    {"CHANGE", "ÄNDERN", "CHANGER", "CAMBIAR", "更改", "МЕНЯТЬ"},
    {"DEFAULT", "STANDARD", "DÉFAUT", "DEFECTO", "默认", "СТАНДАРТ"},
    {"SET", "BELEGEN", "ASSIGNER", "ASIGNAR", "设定", "НАЗНАЧИТЬ"},
    {"RESET", "STANDARD", "DÉFAUT", "DEFECTO", "重置", "СБРОС"},
    {"Aa", "Aa", "Aa", "Aa", "Aa", "Aa"},
    /* the Warpzone baseline: accounts per seat, the pause (warp) menu, sync questions */
    {"The link code did not work: %s", "Der Link-Code hat nicht funktioniert: %s",
     "Le code de liaison n'a pas marché: %s", "El código de enlace no funcionó: %s", "关联码无效：%s", "Код привязки не сработал: %s"},
    {"Linking the account...", "Verknüpfe das Konto...",
     "Liaison du compte...", "Enlazando la cuenta...", "正在关联账号...", "Привязываю аккаунт..."},
    {"Could not switch: %s", "Wechsel nicht möglich: %s",
     "Changement impossible: %s", "No se pudo cambiar: %s", "无法切换：%s", "Не удалось сменить: %s"},
    {"Resume", "Weiter", "Reprendre", "Seguir", "继续", "Продолжить"},
    {"Change mode", "Modus ändern", "Changer de mode", "Cambiar modo", "更改模式", "Сменить режим"},
    {"Switch game", "Spiel wechseln", "Changer de jeu", "Cambiar de juego", "切换游戏", "Сменить игру"},
    {"Players", "Spieler", "Joueurs", "Jugadores", "玩家", "Игроки"},
    {"Quit to menu", "Zurück zum Menü", "Retour au menu", "Volver al menú", "返回菜单", "Выйти в меню"},
    {"Controller of %s disconnected", "Controller von %s getrennt",
     "Manette de %s déconnectée", "Mando de %s desconectado", "%s 的手柄已断开", "Геймпад %s отключён"},
    {"A new controller plays %s", "Ein neuer Controller spielt %s",
     "Une nouvelle manette joue %s", "Un mando nuevo juega como %s", "新手柄控制 %s", "Новый геймпад играет за %s"},
    {"%s plays from the next game on", "%s spielt ab dem nächsten Spiel mit",
     "%s joue dès la prochaine partie", "%s juega desde la próxima partida", "%s 从下一局开始参加", "%s играет со следующей игры"},
    {"Warpzone did not take the name: %s", "Warpzone hat den Namen nicht angenommen: %s",
     "Warpzone n'a pas accepté le nom: %s", "Warpzone no aceptó el nombre: %s", "Warpzone 不接受这个名字：%s", "Warpzone не принял имя: %s"},
    {"%s is a Warpzone name already; pick New account for another", "%s ist schon ein Warpzone-Name; für einen anderen: Neues Konto",
     "%s est déjà un nom Warpzone; choisis Nouveau compte pour un autre", "%s ya es un nombre de Warpzone; elige Cuenta nueva para otro", "%s 已经是 Warpzone 名字；要用别的请选“新账号”", "%s уже имя в Warpzone; для другого выбери Новый аккаунт"},
    {"%s plays again", "%s spielt wieder selbst",
     "%s rejoue lui-même", "%s vuelve a jugar", "%s 重新亲自上场", "%s снова играет сам"},
    {"The server decides the rules of this game", "Die Regeln dieses Spiels bestimmt der Server",
     "Le serveur décide des règles de cette partie", "El servidor decide las reglas de esta partida", "这局游戏的规则由服务器决定", "Правила этой игры задаёт сервер"},
    {"Switching games needs Warpzone", "Spielwechsel geht nur mit Warpzone",
     "Changer de jeu demande Warpzone", "Cambiar de juego necesita Warpzone", "切换游戏需要 Warpzone", "Сменить игру можно только через Warpzone"},
    {"The computer player joins from the next game on", "Der Computerspieler spielt ab dem nächsten Spiel mit",
     "L'ordinateur joue dès la prochaine partie", "El ordenador juega desde la próxima partida", "电脑玩家从下一局开始参加", "Компьютер играет со следующей игры"},
    {"%s left the game", "%s hat das Spiel verlassen",
     "%s a quitté la partie", "%s dejó la partida", "%s 离开了游戏", "%s покинул игру"},
    {"account", "Konto", "compte", "cuenta", "账号", "аккаунт"},
    {"guest", "Gast", "invité", "invitado", "访客", "гость"},
    {"Account, name and team: press Y on your controller (or N on the keyboard)", "Konto, Name und Team: Y am Controller (oder N auf der Tastatur)",
     "Compte, nom et équipe: appuie Y sur ta manette (ou N au clavier)", "Cuenta, nombre y equipo: pulsa Y en tu mando (o N en el teclado)", "账号、名字和队伍：在手柄上按 Y（或键盘上按 N）", "Аккаунт, имя и команда: нажми Y на геймпаде (или N на клавиатуре)"},
    {"Player %d", "Spieler %d", "Joueur %d", "Jugador %d", "玩家 %d", "Игрок %d"},
    {"Your Warpzone account keeps your name, team and progress on every machine.", "Dein Warpzone-Konto nimmt Name, Team und Fortschritt auf jedes Gerät mit.",
     "Ton compte Warpzone garde ton nom, ton équipe et ta progression partout.", "Tu cuenta de Warpzone guarda nombre, equipo y progreso en cada equipo.", "你的 Warpzone 账号会在每台设备上保留名字、队伍和进度。", "Аккаунт Warpzone хранит имя, команду и прогресс на каждом устройстве."},
    {"Enter a link code...", "Link-Code eingeben...",
     "Saisir un code de liaison...", "Escribir un código de enlace...", "输入关联码...", "Ввести код привязки..."},
    {"New account...", "Neues Konto...",
     "Nouveau compte...", "Cuenta nueva...", "新账号...", "Новый аккаунт..."},
    {"Guest (no account)", "Gast (kein Konto)",
     "Invité (sans compte)", "Invitado (sin cuenta)", "访客（无账号）", "Гость (без аккаунта)"},
    {"Account", "Konto", "Compte", "Cuenta", "账号", "Аккаунт"},
    {"Name", "Name", "Nom", "Nombre", "名字", "Имя"},
    {"Team", "Team", "Équipe", "Equipo", "队伍", "Команда"},
    {"No team", "Kein Team", "Sans équipe", "Sin equipo", "无队伍", "Без команды"},
    {"%d games, %d won, best %d lines", "%d Spiele, %d gewonnen, beste %d Reihen",
     "%d parties, %d gagnées, record %d lignes", "%d partidas, %d ganadas, récord %d líneas", "%d 局，胜 %d 局，最佳 %d 行", "%d игр, %d побед, рекорд %d линий"},
    {"That name is taken on Warpzone: choose Name and pick another", "Der Name ist bei Warpzone vergeben: unter Name einen anderen wählen",
     "Ce nom est pris sur Warpzone: choisis Nom et prends-en un autre", "Ese nombre está ocupado en Warpzone: elige Nombre y pon otro", "该名字在 Warpzone 上已被占用：选择“名字”换一个", "Это имя занято в Warpzone: выбери Имя и возьми другое"},
    {"The name is claimed on Warpzone as soon as it can be reached.", "Der Name wird bei Warpzone reserviert, sobald es erreichbar ist.",
     "Le nom est réservé sur Warpzone dès qu'il est joignable.", "El nombre se reserva en Warpzone en cuanto se pueda llegar.", "一旦能连接 Warpzone，就会在上面保留这个名字。", "Имя закрепится в Warpzone, как только он будет доступен."},
    {"Up/Down: choose   Left/Right: change   A: open   B: back", "Hoch/Runter: wählen   Links/Rechts: ändern   A: öffnen   B: zurück",
     "Haut/Bas: choisir   Gauche/Droite: changer   A: ouvrir   B: retour", "Arriba/Abajo: elegir   Izquierda/Derecha: cambiar   A: abrir   B: atrás", "上/下: 选择   左/右: 更改   A: 打开   B: 返回", "Вверх/Вниз: выбор   Влево/Вправо: менять   A: открыть   B: назад"},
    {"Idle", "Pausiert", "Inactif", "Inactivo", "闲置", "Ждёт"},
    {"Next game", "Nächstes Spiel", "Prochaine partie", "Próxima partida", "下一局", "Следующая игра"},
    {"Controller %d", "Controller %d", "Manette %d", "Mando %d", "手柄 %d", "Геймпад %d"},
    {"Touch keys", "Touch-Tasten", "Touches tactiles", "Teclas táctiles", "触摸按键", "Сенсорные кнопки"},
    {"Online", "Online", "En ligne", "En línea", "在线", "Онлайн"},
    {"Free", "Frei", "Libre", "Libre", "空闲", "Свободно"},
    {"Player", "Spieler", "Joueur", "Jugador", "玩家", "Игрок"},
    {"The game goes on: only the moderator can pause it", "Das Spiel läuft weiter: nur der Moderator kann pausieren",
     "La partie continue: seul le modérateur peut la mettre en pause", "La partida sigue: solo el moderador puede pausarla", "游戏继续：只有主持人可以暂停", "Игра идёт дальше: поставить паузу может только модератор"},
    {"{south|key:enter}: choose   {east|key:Q} (hold): quit to the menu", "{south|key:enter}: wählen   {east|key:Q} (halten): zurück zum Menü",
     "{south|key:enter}: choisir   {east|key:Q} (tenir): retour au menu", "{south|key:enter}: elegir   {east|key:Q} (mantener): volver al menú", "{south|key:enter}: 选择   {east|key:Q}（按住）: 返回菜单", "{south|key:enter}: выбор   {east|key:Q} (держать): выйти в меню"},
    {"+ Add a computer player", "+ Computerspieler dazu",
     "+ Ajouter un ordinateur", "+ Añadir un ordenador", "+ 添加电脑玩家", "+ Добавить компьютер"},
    {"A/Left/Right: player, computer or idle   X: remove   B: back", "A/Links/Rechts: Spieler, Computer oder pausiert   X: entfernen   B: zurück",
     "A/Gauche/Droite: joueur, ordinateur ou inactif   X: retirer   B: retour", "A/Izquierda/Derecha: jugador, ordenador o inactivo   X: quitar   B: atrás", "A/左/右: 玩家、电脑或闲置   X: 移除   B: 返回", "A/Влево/Вправо: игрок, компьютер или ждёт   X: убрать   B: назад"},
    {"Looking for games everybody here can play...", "Suche Spiele, die alle hier spielen können...",
     "Recherche de jeux que tout le monde ici peut jouer...", "Buscando juegos que todos aquí puedan jugar...", "正在查找这里所有人都能玩的游戏...", "Ищу игры, в которые могут играть все здесь..."},
    {"No other Warpzone game everybody here can play", "Kein anderes Warpzone-Spiel, das alle hier spielen können",
     "Aucun autre jeu Warpzone que tout le monde ici peut jouer", "Ningún otro juego de Warpzone que todos aquí puedan jugar", "没有其他所有人都能玩的 Warpzone 游戏", "Нет другой игры Warpzone, в которую могут играть все здесь"},
    {"A: switch (everybody comes along)   B: back", "A: wechseln (alle kommen mit)   B: zurück",
     "A: changer (tout le monde suit)   B: retour", "A: cambiar (todos vienen)   B: atrás", "A: 切换（所有人一起）   B: 返回", "A: сменить (все идут вместе)   B: назад"},
    {"%ld min ago", "vor %ld Min.", "il y a %ld min", "hace %ld min", "%ld 分钟前", "%ld мин назад"},
    {"%ld h ago", "vor %ld Std.", "il y a %ld h", "hace %ld h", "%ld 小时前", "%ld ч назад"},
    {"%ld days ago", "vor %ld Tagen", "il y a %ld jours", "hace %ld días", "%ld 天前", "%ld дн назад"},
    {"Newer progress of %s is on Warpzone", "Bei Warpzone liegt neuerer Fortschritt von %s",
     "Une progression plus récente de %s est sur Warpzone", "Hay un progreso más nuevo de %s en Warpzone", "Warpzone 上有 %s 更新的进度", "В Warpzone есть более новый прогресс %s"},
    {"Use it instead of the progress on this machine?", "Statt des Fortschritts auf diesem Gerät verwenden?",
     "L'utiliser au lieu de celle de cet appareil?", "¿Usarlo en lugar del progreso de este equipo?", "用它代替本机上的进度吗？", "Использовать его вместо прогресса на этом устройстве?"},
    {"{south|key:enter}: use it   {east|key:esc}: keep this machine's   {north|key:N}: always the newest", "{south|key:enter}: verwenden   {east|key:esc}: diesen behalten   {north|key:N}: immer den neuesten",
     "{south|key:enter}: l'utiliser   {east|key:esc}: garder celle-ci   {north|key:N}: toujours la plus récente", "{south|key:enter}: usarlo   {east|key:esc}: quedarse con este   {north|key:N}: siempre el más nuevo", "{south|key:enter}: 使用   {east|key:esc}: 保留本机的   {north|key:N}: 总是用最新的", "{south|key:enter}: использовать   {east|key:esc}: оставить этот   {north|key:N}: всегда новейший"},
    {"Upload the progress of %s to Warpzone?", "Fortschritt von %s zu Warpzone hochladen?",
     "Envoyer la progression de %s sur Warpzone?", "¿Subir el progreso de %s a Warpzone?", "把 %s 的进度上传到 Warpzone 吗？", "Загрузить прогресс %s в Warpzone?"},
    {"Then it follows you to every machine.", "Dann folgt er dir auf jedes Gerät.",
     "Elle te suivra alors sur chaque appareil.", "Así te sigue a cada equipo.", "这样它会跟着你到每台设备。", "Тогда он будет с тобой на каждом устройстве."},
    {"{south|key:enter}: upload   {east|key:esc}: not now   {north|key:N}: always", "{south|key:enter}: hochladen   {east|key:esc}: nicht jetzt   {north|key:N}: immer",
     "{south|key:enter}: envoyer   {east|key:esc}: pas maintenant   {north|key:N}: toujours", "{south|key:enter}: subir   {east|key:esc}: ahora no   {north|key:N}: siempre", "{south|key:enter}: 上传   {east|key:esc}: 暂不   {north|key:N}: 总是", "{south|key:enter}: загрузить   {east|key:esc}: не сейчас   {north|key:N}: всегда"},
    {"Warp: play again as last time", "Warp: weiterspielen wie zuletzt",
     "Warp: rejouer comme la dernière fois", "Warp: jugar como la última vez", "Warp：像上次一样再玩", "Warp: играть как в прошлый раз"},    /* friends (Warpzone) */
    {"Open a room for friends only", "Raum nur für Freunde öffnen",
     "Ouvrir une salle pour amis seulement", "Abrir una sala solo para amigos", "开一个仅限好友的房间", "Открыть комнату только для друзей"},
    {"Friends...", "Freunde...", "Amis...", "Amigos...", "好友...", "Друзья..."},
    {"Friends", "Freunde", "Amis", "Amigos", "好友", "Друзья"},
    {"1 friend request", "1 Freundschaftsanfrage", "1 demande d'ami", "1 solicitud de amistad", "1 个好友请求", "1 запрос в друзья"},
    {"%d friend requests", "%d Freundschaftsanfragen", "%d demandes d'ami", "%d solicitudes de amistad", "%d 个好友请求", "Запросов в друзья: %d"},
    {"%d online", "%d online", "%d en ligne", "%d en línea", "%d 人在线", "%d в сети"},
    {"friends only", "nur Freunde", "amis seulement", "solo amigos", "仅限好友", "только друзья"},
    {"Warpzone room for friends only - your friends find it under Play over Warpzone", "Warpzone-Raum nur für Freunde - deine Freunde finden ihn unter Mit Warpzone spielen",
     "Salle Warpzone pour amis seulement - tes amis la trouvent sous Jouer via Warpzone", "Sala de Warpzone solo para amigos - tus amigos la ven en Jugar por Warpzone", "仅限好友的 Warpzone 房间 - 好友可在“通过 Warpzone 游戏”中找到", "Комната Warpzone только для друзей - друзья найдут её в «Играть через Warpzone»"},
    {"%s - your friend code: %s", "%s - dein Freundescode: %s", "%s - ton code ami: %s", "%s - tu código de amigo: %s", "%s - 你的好友代码：%s", "%s - твой код друга: %s"},
    {"Add a friend by name...", "Freund per Name hinzufügen...", "Ajouter un ami par son nom...", "Añadir un amigo por nombre...", "按名字添加好友...", "Добавить друга по имени..."},
    {"Add a friend by friend code...", "Freund per Freundescode hinzufügen...", "Ajouter un ami par code ami...", "Añadir un amigo por código...", "按好友代码添加好友...", "Добавить друга по коду..."},
    {"No friends yet: add one by their Warpzone name or friend code", "Noch keine Freunde: füge einen per Warpzone-Name oder Freundescode hinzu",
     "Pas encore d'amis: ajoutes-en un par son nom Warpzone ou son code ami", "Aún no tienes amigos: añade uno por su nombre de Warpzone o su código", "还没有好友：用 Warpzone 名字或好友代码添加一个", "Друзей пока нет: добавь по имени в Warpzone или по коду друга"},
    {"Friends see when you play and find your friends-only rooms.", "Freunde sehen, wann du spielst, und finden deine Räume nur für Freunde.",
     "Tes amis voient quand tu joues et trouvent tes salles pour amis.", "Tus amigos ven cuándo juegas y encuentran tus salas solo para amigos.", "好友能看到你何时在玩，并能找到你仅限好友的房间。", "Друзья видят, когда ты играешь, и находят твои комнаты для друзей."},
    {"Up/Down: choose   A/Enter: OK   X/S: remove   Y/N: block   B/Esc: back", "Auf/Ab: wählen   A/Enter: OK   X/S: entfernen   Y/N: blockieren   B/Esc: zurück",
     "Haut/Bas: choisir   A/Entrée: OK   X/S: retirer   Y/N: bloquer   B/Échap: retour", "Arriba/Abajo: elegir   A/Intro: OK   X/S: quitar   Y/N: bloquear   B/Esc: atrás", "上/下: 选择   A/Enter: 确定   X/S: 删除   Y/N: 屏蔽   B/Esc: 返回", "Вверх/Вниз: выбор   A/Enter: OK   X/S: удалить   Y/N: блок   B/Esc: назад"},
    {"wants to be your friend - A: yes, X: no", "möchte dein Freund sein - A: ja, X: nein", "veut être ton ami - A: oui, X: non", "quiere ser tu amigo - A: sí, X: no", "想加你为好友 - A: 同意, X: 拒绝", "хочет дружить - A: да, X: нет"},
    {"asked, no answer yet", "gefragt, noch keine Antwort", "demandé, pas encore de réponse", "pedido, aún sin respuesta", "已发送，尚未回复", "запрос отправлен, ответа нет"},
    {"blocked", "blockiert", "bloqué", "bloqueado", "已屏蔽", "заблокирован"},
    {"offline", "offline", "hors ligne", "desconectado", "离线", "не в сети"},
    {"online", "online", "en ligne", "en línea", "在线", "в сети"},
    {"room open - A: join", "Raum offen - A: beitreten", "salle ouverte - A: rejoindre", "sala abierta - A: unirse", "房间已开 - A: 加入", "комната открыта - A: войти"},
    {"online, playing TetriNET", "online, spielt TetriNET", "en ligne, joue à TetriNET", "en línea, juega TetriNET", "在线，正在玩 TetriNET", "в сети, играет в TetriNET"},
    {"online, playing %s", "online, spielt %s", "en ligne, joue à %s", "en línea, juega %s", "在线，正在玩 %s", "в сети, играет в %s"},
    {"Press again to block (they are not told)", "Nochmal drücken zum Blockieren (wird nicht mitgeteilt)",
     "Appuie encore pour bloquer (sans prévenir)", "Pulsa otra vez para bloquear (no se le avisa)", "再按一次屏蔽（对方不会知道）", "Нажми ещё раз, чтобы заблокировать (он не узнает)"},
    {"Press again to remove from your friends", "Nochmal drücken zum Entfernen aus deinen Freunden",
     "Appuie encore pour le retirer de tes amis", "Pulsa otra vez para quitarlo de tus amigos", "再按一次从好友中删除", "Нажми ещё раз, чтобы удалить из друзей"},
    {"Press again to take the request back", "Nochmal drücken zum Zurückziehen der Anfrage",
     "Appuie encore pour retirer la demande", "Pulsa otra vez para retirar la solicitud", "再按一次撤回请求", "Нажми ещё раз, чтобы отозвать запрос"},
    {"Press again to unblock", "Nochmal drücken zum Entsperren", "Appuie encore pour débloquer", "Pulsa otra vez para desbloquear", "再按一次解除屏蔽", "Нажми ещё раз, чтобы разблокировать"},
    {"Their Warpzone name", "Sein oder ihr Warpzone-Name", "Son nom Warpzone", "Su nombre de Warpzone", "对方的 Warpzone 名字", "Имя друга в Warpzone"},
    {"Their friend code (they see it at the top of their Friends)", "Der Freundescode (steht oben unter Freunde)",
     "Son code ami (en haut de ses Amis)", "Su código de amigo (lo ve arriba en Amigos)", "对方的好友代码（在其“好友”页顶部）", "Код друга (он виден вверху в «Друзья»)"},
    {"D-pad/A: type   X: delete   Start/GO/Enter: ask   B/Esc: back", "Steuerkreuz/A: tippen   X: löschen   Start/GO/Enter: anfragen   B/Esc: zurück",
     "Croix/A: taper   X: effacer   Start/GO/Entrée: demander   B/Échap: retour", "Cruceta/A: escribir   X: borrar   Start/GO/Intro: pedir   B/Esc: atrás", "方向键/A: 输入   X: 删除   Start/GO/Enter: 发送   B/Esc: 返回", "Крестовина/A: ввод   X: стереть   Start/GO/Enter: отправить   B/Esc: назад"},
    {"ASK", "FRAGEN", "DEMANDER", "PEDIR", "发送", "ЗАПРОС"},
    {"REMOVE", "ENTFERNEN", "RETIRER", "QUITAR", "删除", "УДАЛИТЬ"},
    {"BLOCK", "BLOCKIEREN", "BLOQUER", "BLOQUEAR", "屏蔽", "БЛОК"},
    {"%s is now your friend", "%s ist jetzt dein Freund", "%s est maintenant ton ami", "%s ya es tu amigo", "%s 现在是你的好友", "%s теперь твой друг"},
    {"Friend request sent to %s", "Freundschaftsanfrage an %s gesendet", "Demande d'ami envoyée à %s", "Solicitud de amistad enviada a %s", "已向 %s 发送好友请求", "Запрос в друзья отправлен: %s"},
    {"%s is blocked", "%s ist blockiert", "%s est bloqué", "%s está bloqueado", "已屏蔽 %s", "%s заблокирован"},
    {"%s has no open room right now", "%s hat gerade keinen offenen Raum", "%s n'a pas de salle ouverte", "%s no tiene ninguna sala abierta ahora", "%s 现在没有开放的房间", "У %s сейчас нет открытой комнаты"},
    {"%s wants to be your friend (Warpzone: Friends)", "%s möchte dein Freund sein (Warpzone: Freunde)",
     "%s veut être ton ami (Warpzone: Amis)", "%s quiere ser tu amigo (Warpzone: Amigos)", "%s 想加你为好友（Warpzone：好友）", "%s хочет дружить (Warpzone: Друзья)"},
    /* achievements (achieve.c; the descriptor repeats names and descriptions) */
    {"%s: achievement unlocked", "%s: Erfolg freigeschaltet", "%s: succès débloqué", "%s: logro desbloqueado", "%s：解锁成就", "%s: достижение получено"},
    {"Achievements (%d of %d)", "Erfolge (%d von %d)", "Succès (%d sur %d)", "Logros (%d de %d)", "成就（%d / %d）", "Достижения (%d из %d)"},
    {"Guests earn no achievements: choose an account", "Gäste sammeln keine Erfolge: wähle ein Konto", "Les invités ne gagnent pas de succès: choisis un compte", "Los invitados no ganan logros: elige una cuenta", "访客无法获得成就：请选择账号", "Гости не получают достижений: выбери аккаунт"},
    {"Not yet: ", "Noch nicht: ", "Pas encore: ", "Aún no: ", "尚未获得：", "Ещё нет: "},
    {"First drop", "Erster Stein", "Première pièce", "Primera pieza", "第一块", "Первая фигура"},
    {"Play a game to the end", "Spiele ein Spiel bis zum Ende",
     "Joue une partie jusqu'au bout", "Juega una partida hasta el final", "完整地玩完一局", "Сыграй партию до конца"},
    {"Last one standing", "Letzter im Feld", "Dernier debout", "El último en pie", "坚持到最后", "Последний выживший"},
    {"Win a game against at least one other player", "Gewinne ein Spiel gegen mindestens einen anderen Spieler",
     "Gagne une partie contre au moins un autre joueur", "Gana una partida contra al menos otro jugador", "在至少有一名对手的对局中获胜", "Выиграй партию хотя бы у одного соперника"},
    {"Four at once", "Vier auf einmal", "Quatre d'un coup", "Cuatro de golpe", "一次四行", "Четыре разом"},
    {"Clear four lines with one piece", "Räume vier Reihen mit einem Stein ab",
     "Efface quatre lignes avec une seule pièce", "Borra cuatro líneas con una sola pieza", "用一个方块消除四行", "Убери четыре линии одной фигурой"},
    {"Special delivery", "Sonderlieferung", "Livraison spéciale", "Entrega especial", "特快专递", "Особая доставка"},
    {"Use a special", "Setze ein Spezial ein",
     "Utilise un spécial", "Usa un especial", "使用一个道具", "Примени спецблок"},
    {"Untouchable", "Unantastbar", "Intouchable", "Intocable", "刀枪不入", "Неприкасаемый"},
    {"Let Immunity stop a special sent at you", "Lass Immunität ein Spezial gegen dich abwehren",
     "Laisse l'Immunité arrêter un spécial lancé sur toi", "Deja que la Inmunidad pare un especial contra ti", "让免疫挡下对你使用的道具", "Пусть Иммунитет остановит спецблок против тебя"},
    {"Fifty lines", "Fünfzig Reihen", "Cinquante lignes", "Cincuenta líneas", "五十行", "Пятьдесят линий"},
    {"Clear 50 lines in one game", "Räume 50 Reihen in einem Spiel ab",
     "Efface 50 lignes en une partie", "Borra 50 líneas en una partida", "在一局中消除 50 行", "Убери 50 линий за одну партию"},
    {"Under fire", "Unter Beschuss", "Sous le feu", "Bajo fuego", "枪林弹雨", "Под огнём"},
    {"Win a game after five specials from others hit you", "Gewinne ein Spiel, nachdem dich fünf Specials anderer getroffen haben",
     "Gagne une partie après avoir reçu cinq spéciaux des autres", "Gana una partida después de recibir cinco especiales de otros", "被别人的道具击中五次后仍赢得对局", "Выиграй партию, получив пять спецблоков от других"},
    {"Full house", "Volles Haus", "Salle comble", "Lleno total", "满座", "Аншлаг"},
    {"Win a game that started with six or more players", "Gewinne ein Spiel, das mit sechs oder mehr Spielern begann",
     "Gagne une partie commencée à six joueurs ou plus", "Gana una partida que empezó con seis o más jugadores", "赢得一局开始时有六名或更多玩家的对局", "Выиграй партию, начатую шестью или более игроками"},
    {"Machine breaker", "Maschinenstürmer", "Briseur de machines", "Rompemáquinas", "机器克星", "Гроза машин"},
    {"Win a game against a Hard computer player", "Gewinne ein Spiel gegen einen schweren Computergegner",
     "Gagne une partie contre un ordinateur difficile", "Gana una partida contra un ordenador difícil", "在有困难电脑玩家的对局中获胜", "Выиграй партию у сложного компьютера"},
    {"Team player", "Teamplayer", "Esprit d'équipe", "Juego en equipo", "团队精神", "Командный игрок"},
    {"Win a game in a team with another player", "Gewinne ein Spiel im Team mit einem anderen Spieler",
     "Gagne une partie en équipe avec un autre joueur", "Gana una partida en equipo con otro jugador", "与另一名玩家组队赢得一局", "Выиграй партию в команде с другим игроком"},
    {"Ten wins", "Zehn Siege", "Dix victoires", "Diez victorias", "十场胜利", "Десять побед"},
    {"Win ten games", "Gewinne zehn Spiele",
     "Gagne dix parties", "Gana diez partidas", "赢得十局", "Выиграй десять партий"},
    {"Couch party", "Sofa-Party", "Soirée canapé", "Fiesta en el sofá", "沙发派对", "Диванная вечеринка"},
    {"Play a game with four or more people on one screen", "Spiele ein Spiel mit vier oder mehr Leuten an einem Bildschirm",
     "Joue une partie à quatre ou plus sur un seul écran", "Juega una partida con cuatro o más personas en una pantalla", "四人或更多人在同一屏幕上玩一局", "Сыграй партию вчетвером или больше у одного экрана"},
    /* replays (replay.c) */
    {"Replays", "Wiederholungen", "Replays", "Repeticiones", "回放", "Повторы"},
    {"No replays yet: every game played here is recorded", "Noch keine Wiederholungen: jedes Spiel hier wird aufgezeichnet",
     "Pas encore de replay: chaque partie jouée ici est enregistrée", "Aún no hay repeticiones: cada partida jugada aquí se graba", "还没有回放：在这里玩的每局都会被录下", "Повторов пока нет: каждая игра здесь записывается"},
    {"Up/Down: choose   A/Enter: watch   B/Esc: back", "Auf/Ab: wählen   A/Enter: ansehen   B/Esc: zurück",
     "Haut/Bas: choisir   A/Entrée: regarder   B/Échap: retour", "Arriba/Abajo: elegir   A/Intro: ver   B/Esc: atrás", "上/下: 选择   A/Enter: 观看   B/Esc: 返回", "Вверх/Вниз: выбор   A/Enter: смотреть   B/Esc: назад"},
    {"A: play/pause   Left/Right: 10 s   Up/Down: speed   B: back", "A: Start/Pause   Links/Rechts: 10 s   Auf/Ab: Tempo   B: zurück",
     "A: lecture/pause   Gauche/Droite: 10 s   Haut/Bas: vitesse   B: retour", "A: ver/pausa   Izq./Der.: 10 s   Arriba/Abajo: velocidad   B: atrás", "A: 播放/暂停   左/右: 10 秒   上/下: 速度   B: 返回", "A: пуск/пауза   Влево/Вправо: 10 с   Вверх/Вниз: скорость   B: назад"},
    {"%s wins", "%s gewinnt", "%s gagne", "%s gana", "%s 获胜", "%s побеждает"},
    {"From here on the replay may differ from the game", "Ab hier kann die Wiederholung vom Spiel abweichen",
     "À partir d'ici, le replay peut différer de la partie", "Desde aquí la repetición puede diferir de la partida", "从这里开始，回放可能与实际游戏不同", "Отсюда повтор может отличаться от игры"},
    {"This replay cannot be played", "Diese Wiederholung lässt sich nicht abspielen",
     "Ce replay ne peut pas être lu", "Esta repetición no se puede reproducir", "无法播放此回放", "Этот повтор нельзя воспроизвести"},
    {"-10 S", "-10 S", "-10 S", "-10 S", "-10 秒", "-10 С"},
    {"+10 S", "+10 S", "+10 S", "+10 S", "+10 秒", "+10 С"},
    {"SPEED", "TEMPO", "VITESSE", "VELOCIDAD", "速度", "СКОРОСТЬ"},
    {"PLAY", "START", "LECTURE", "VER", "播放", "ПУСК"},
    /* ranked games, leaderboards, spectators */
    {"1 vs 1", "1 gegen 1", "1 contre 1", "1 contra 1", "1 对 1", "1 на 1"},
    {"Free for all, 4 players", "Jeder gegen jeden, 4", "Chacun pour soi, 4", "Todos contra todos, 4", "混战，4 人", "Каждый за себя, 4"},
    {"Free for all, 6 players", "Jeder gegen jeden, 6", "Chacun pour soi, 6", "Todos contra todos, 6", "混战，6 人", "Каждый за себя, 6"},
    {"Wins", "Siege", "Victoires", "Victorias", "胜利", "Победы"},
    {"Lines", "Reihen", "Lignes", "Líneas", "行数", "Линии"},
    {"Tetrises", "Tetrisse", "Tetris", "Tetris", "四行消除", "Тетрисы"},
    {"Best game", "Bestes Spiel", "Meilleure partie", "Mejor partida", "最佳一局", "Лучшая игра"},
    {"games won", "gewonnene Spiele", "parties gagnées", "partidas ganadas", "赢得的对局", "выигранные игры"},
    {"lines cleared", "abgeräumte Reihen", "lignes effacées", "líneas borradas", "消除的行数", "убранные линии"},
    {"four lines at once", "vier Reihen auf einmal", "quatre lignes d'un coup", "cuatro líneas de golpe", "一次消除四行", "четыре линии разом"},
    {"specials used", "eingesetzte Specials", "spéciaux utilisés", "especiales usados", "使用的道具", "применённые спецблоки"},
    {"points in one game", "Punkte in einem Spiel", "points en une partie", "puntos en una partida", "一局中的得分", "очки за одну игру"},
    {"Left the queue", "Warteschlange verlassen", "File quittée", "Has salido de la cola", "已离开队列", "Ты вышел из очереди"},
    {"Ranked games are for one player on this machine", "Ranglistenspiele sind für einen Spieler an diesem Gerät",
     "Les parties classées se jouent à un seul joueur par appareil", "Las partidas clasificatorias son para un jugador por equipo", "排位赛每台设备只能一名玩家", "Рейтинговые игры - для одного игрока на устройстве"},
    {"This match could not be reported", "Dieses Match konnte nicht gemeldet werden",
     "Ce match n'a pas pu être envoyé", "No se pudo enviar esta partida", "无法上报这场比赛", "Не удалось отправить результат матча"},
    {"Match found: joining...", "Match gefunden: trete bei...", "Match trouvé: connexion...", "Partida encontrada: uniéndote...", "找到比赛：正在加入...", "Матч найден: вход..."},
    {"The match is rated", "Das Match ist gewertet", "Le match est classé", "La partida cuenta", "比赛已计分", "Матч засчитан"},
    {"The players' results differ: the match is not rated", "Die Ergebnisse der Spieler weichen ab: das Match zählt nicht",
     "Les résultats des joueurs diffèrent: le match ne compte pas", "Los resultados no coinciden: la partida no cuenta", "玩家上报的结果不一致：比赛不计分", "Результаты игроков расходятся: матч не засчитан"},
    {"This game cannot be watched", "Dieses Spiel kann nicht zugeschaut werden",
     "Cette partie ne peut pas être regardée", "Esta partida no se puede ver", "无法观看这局游戏", "Эту игру нельзя смотреть"},
    {"Ranked games...", "Ranglistenspiele...", "Parties classées...", "Partidas clasificatorias...", "排位赛...", "Рейтинговые игры..."},
    {"Leaderboards...", "Bestenlisten...", "Classements...", "Clasificaciones...", "排行榜...", "Таблицы лидеров..."},
    {"A/Enter: join   Y/N: watch   X/S: ask again   B/Esc: back", "A/Enter: beitreten   Y/N: zuschauen   X/S: neu fragen   B/Esc: zurück",
     "A/Entrée: rejoindre   Y/N: regarder   X/S: redemander   B/Échap: retour", "A/Intro: unirse   Y/N: mirar   X/S: preguntar   B/Esc: atrás", "A/Enter: 加入   Y/N: 观看   X/S: 刷新   B/Esc: 返回", "A/Enter: войти   Y/N: смотреть   X/S: обновить   B/Esc: назад"},
    {"Ranked games", "Ranglistenspiele", "Parties classées", "Partidas clasificatorias", "排位赛", "Рейтинговые игры"},
    {"Waiting for players: %d in the queue (%d s)", "Warte auf Spieler: %d in der Schlange (%d s)",
     "En attente de joueurs: %d dans la file (%d s)", "Esperando jugadores: %d en la cola (%d s)", "等待玩家：队列中 %d 人（%d 秒）", "Ждём игроков: %d в очереди (%d с)"},
    {"%s: rating %lld, rank %d", "%s: Wertung %lld, Platz %d", "%s: cote %lld, rang %d", "%s: puntuación %lld, puesto %d", "%s：积分 %lld，第 %d 名", "%s: рейтинг %lld, место %d"},
    {"%s: no rating yet (five games place you)", "%s: noch keine Wertung (fünf Spiele platzieren dich)",
     "%s: pas encore de cote (cinq parties te classent)", "%s: aún sin puntuación (cinco partidas te clasifican)", "%s：还没有积分（打满五局后上榜）", "%s: рейтинга пока нет (нужно пять игр)"},
    {"Season %s - rating, wins / games", "Saison %s - Wertung, Siege / Spiele", "Saison %s - cote, victoires / parties",
     "Temporada %s - puntuación, victorias / partidas", "赛季 %s - 积分，胜场 / 局数", "Сезон %s - рейтинг, победы / игры"},
    {"Nobody is rated in this queue yet", "In dieser Schlange ist noch niemand gewertet", "Personne n'est encore classé dans cette file",
     "Nadie tiene puntuación en esta cola todavía", "这个队列还没有人上榜", "В этой очереди пока никого нет в рейтинге"},
    {"%d more still playing their first five games", "%d weitere spielen noch ihre ersten fünf Spiele",
     "%d autres jouent encore leurs cinq premières parties", "%d más juegan aún sus cinco primeras partidas", "另有 %d 人还在打前五局", "Ещё %d играют свои первые пять игр"},
    {"A/Enter or B/Esc: leave the queue", "A/Enter oder B/Esc: Warteschlange verlassen", "A/Entrée ou B/Échap: quitter la file",
     "A/Intro o B/Esc: salir de la cola", "A/Enter 或 B/Esc: 离开队列", "A/Enter или B/Esc: выйти из очереди"},
    {"Left/Right: queue   A/Enter: play ranked   X/S: ask again   B/Esc: back", "Links/Rechts: Schlange   A/Enter: spielen   X/S: neu fragen   B/Esc: zurück",
     "Gauche/Droite: file   A/Entrée: jouer   X/S: redemander   B/Échap: retour", "Izq./Der.: cola   A/Intro: jugar   X/S: preguntar   B/Esc: atrás",
     "左/右: 队列   A/Enter: 开始排位   X/S: 刷新   B/Esc: 返回", "Влево/Вправо: очередь   A/Enter: играть   X/S: обновить   B/Esc: назад"},
    {"Leaderboards", "Bestenlisten", "Classements", "Clasificaciones", "排行榜", "Таблицы лидеров"},
    {"Nobody is on this board yet", "Auf dieser Liste steht noch niemand", "Personne n'est encore dans ce classement",
     "Aún no hay nadie en esta clasificación", "这个排行榜上还没有人", "В этой таблице пока никого нет"},
    {"Every player with a Warpzone account gets onto the boards after each game.", "Jeder Spieler mit Warpzone-Konto kommt nach jedem Spiel auf die Listen.",
     "Chaque joueur avec un compte Warpzone entre au classement après chaque partie.", "Cada jugador con cuenta de Warpzone entra en las listas tras cada partida.",
     "每个有 Warpzone 账号的玩家每局结束后都会上榜。", "Каждый игрок с аккаунтом Warpzone попадает в таблицы после каждой игры."},
    {"Left/Right: board   X/S: ask again   B/Esc: back", "Links/Rechts: Liste   X/S: neu fragen   B/Esc: zurück",
     "Gauche/Droite: classement   X/S: redemander   B/Échap: retour", "Izq./Der.: lista   X/S: preguntar   B/Esc: atrás",
     "左/右: 排行榜   X/S: 刷新   B/Esc: 返回", "Влево/Вправо: таблица   X/S: обновить   B/Esc: назад"},
    {"Watching live", "Live zuschauen", "En direct", "En directo", "实时观看", "Прямой эфир"},
    {"Waiting for the game...", "Warte auf das Spiel...", "En attente de la partie...", "Esperando la partida...", "等待游戏...", "Ждём игру..."},
    {"You are watching: nobody sees you, you take no seat   B/Esc: leave", "Du schaust zu: niemand sieht dich, du nimmst keinen Platz   B/Esc: gehen",
     "Tu regardes: personne ne te voit, tu ne prends pas de place   B/Échap: partir", "Estás mirando: nadie te ve, no ocupas sitio   B/Esc: salir",
     "你在观看：没人看得到你，你不占位置   B/Esc: 离开", "Ты зритель: тебя не видно, место не занято   B/Esc: выйти"},
};

/* Core log lines with one %s each; the most specific template comes first. */
static const char *const templates[][GTN_LANG_COUNT] = {
    {"*** The game has started", "*** Das Spiel hat begonnen",
     "*** La partie a commencé", "*** La partida ha empezado", "*** 游戏开始了", "*** Игра началась"},
    {"*** A game is in progress", "*** Ein Spiel läuft gerade",
     "*** Une partie est en cours", "*** Hay una partida en curso", "*** 游戏正在进行", "*** Идёт игра"},
    {"*** The game is paused", "*** Das Spiel ist pausiert",
     "*** La partie est en pause", "*** La partida está en pausa", "*** 游戏已暂停", "*** Игра на паузе"},
    {"*** The game continues", "*** Das Spiel geht weiter",
     "*** La partie continue", "*** La partida sigue", "*** 游戏继续", "*** Игра продолжается"},
    {"*** The game has ended", "*** Das Spiel ist beendet",
     "*** La partie est terminée", "*** La partida ha terminado", "*** 游戏结束了", "*** Игра окончена"},
    {"*** Connected to %s", "*** Verbunden mit %s",
     "*** Connecté à %s", "*** Conectado a %s", "*** 已连接到 %s", "*** Подключено к %s"},
    {"*** Disconnected: %s", "*** Verbindung getrennt: %s",
     "*** Déconnecté: %s", "*** Desconectado: %s", "*** 已断开：%s", "*** Отключено: %s"},
    {"*** Team %s has won the game", "*** Team %s hat das Spiel gewonnen",
     "*** L'équipe %s a gagné la partie", "*** El equipo %s ha ganado la partida", "*** 队伍 %s 赢得了游戏", "*** Команда %s выиграла игру"},
    {"*** %s has won the game", "*** %s hat das Spiel gewonnen",
     "*** %s a gagné la partie", "*** %s ha ganado la partida", "*** %s 赢得了游戏", "*** %s выигрывает игру"},
    {"*** %s has been kicked", "*** %s wurde entfernt",
     "*** %s a été exclu", "*** %s ha sido expulsado", "*** %s 被踢出了", "*** %s исключён"},
    {"*** %s has joined", "*** %s ist beigetreten",
     "*** %s a rejoint", "*** %s se ha unido", "*** %s 加入了", "*** %s вошёл"},
    {"*** %s has left", "*** %s ist gegangen",
     "*** %s est parti", "*** %s se ha ido", "*** %s 离开了", "*** %s вышел"},
    {"cannot find server '%s'", "Server '%s' nicht gefunden",
     "serveur '%s' introuvable", "no se encuentra el servidor '%s'", "找不到服务器 '%s'", "сервер '%s' не найден"},
    {"cannot connect to '%s'", "keine Verbindung zu '%s'",
     "impossible de se connecter à '%s'", "no se puede conectar a '%s'", "无法连接到 '%s'", "не удалось подключиться к '%s'"},
};

static const char *const specials[GTN_LANG_COUNT][TN_SB_COUNT] = {
    [GTN_LANG_DE] = {"1 Zeile dazu", "2 Zeilen dazu", "4 Zeilen dazu", "Zeile dazu", "Zeile weg",
        "Feld leeren", "Zufällig löschen", "Felder tauschen", "Specials löschen",
        "Schwerkraft", "Blockbeben", "Blockbombe",
        "Immunität", "Spalte weg", "Teile mutieren", "Dunkelheit", "Verwirrung"},
    [GTN_LANG_FR] = {"1 ligne ajoutée", "2 lignes ajoutées", "4 lignes ajoutées", "Ajout de ligne", "Efface ligne",
        "Champ rasé", "Effacement au hasard", "Échange de champs", "Efface spéciaux",
        "Gravité", "Séisme", "Bombe",
        "Immunité", "Efface colonne", "Pièces mutées", "Obscurité", "Confusion"},
    [GTN_LANG_ES] = {"1 línea añadida", "2 líneas añadidas", "4 líneas añadidas", "Añadir línea", "Quitar línea",
        "Arrasar campo", "Borrado al azar", "Cambiar campos", "Quitar especiales",
        "Gravedad", "Terremoto", "Bomba",
        "Inmunidad", "Quitar columna", "Mutar piezas", "Oscuridad", "Confusión"},
    [GTN_LANG_ZH] = {"加 1 行", "加 2 行", "加 4 行", "加一行", "消一行",
        "清空场地", "随机消除", "交换场地", "清除道具",
        "方块重力", "方块地震", "方块炸弹",
        "免疫", "消一列", "变异方块", "黑暗", "混乱"},
    [GTN_LANG_RU] = {"+1 линия", "+2 линии", "+4 линии", "Добавить линию", "Убрать линию",
        "Очистить поле", "Случайно стереть", "Обмен полями", "Стереть спецблоки",
        "Гравитация", "Землетрясение", "Бомба",
        "Иммунитет", "Убрать столбец", "Мутация фигур", "Тьма", "Путаница"},
};

/* "<special> on <nick> by <nick>", "<special> to All by <nick>" and the word for the server */
static const char *const attack_on[GTN_LANG_COUNT] = {
    "%s on %.*s by %s", "%s auf %.*s von %s", "%s sur %.*s par %s", "%s a %.*s de %s", "%s 对 %.*s，来自 %s", "%s на %.*s от %s"};
static const char *const attack_all[GTN_LANG_COUNT] = {
    "%s to All by %s", "%s an alle von %s", "%s à tous par %s", "%s a todos de %s", "%s 对所有人，来自 %s", "%s всем от %s"};
static const char *const server_word[GTN_LANG_COUNT] = {"server", "Server", "le serveur", "Servidor", "服务器", "сервера"};

static const char *const codes[GTN_LANG_COUNT] = {"en", "de", "fr", "es", "zh-Hans", "ru"};
static const char *const endonyms[GTN_LANG_COUNT] = {"English", "Deutsch", "Français", "Español", "简体中文", "Русский"};

void gtn_lang_set(enum gtn_lang l) { current = l >= 0 && l < GTN_LANG_COUNT ? l : GTN_LANG_EN; }
enum gtn_lang gtn_lang_get(void) { return current; }

int gtn_lang_from_tag(const char *tag)
{
    if (!tag) return -1;
    size_t n = strcspn(tag, "-_.@");
    int found = -1;
    for (int l = 0; l < GTN_LANG_COUNT; l++)
        if (n == 2 && !SDL_strncasecmp(tag, codes[l], 2)) found = l;
    /* Simplified Chinese only: Traditional (zh-Hant, Taiwan, Hong Kong, Macau) gets English, as in
     * the Warpzone launcher, until there are texts for it */
    if (found == GTN_LANG_ZH && tag[n] && tag[n] != '.' && tag[n] != '@') {
        const char *rest = tag + n + 1;
        if (!SDL_strncasecmp(rest, "Hant", 4) || !SDL_strncasecmp(rest, "TW", 2) || !SDL_strncasecmp(rest, "HK", 2) ||
            !SDL_strncasecmp(rest, "MO", 2))
            return -1;
    }
    return found;
}

enum gtn_lang gtn_lang_detect(void)
{
    /* The first preferred language that is one of ours. */
    enum gtn_lang found = GTN_LANG_EN;
    SDL_Locale *list = SDL_GetPreferredLocales();
    for (SDL_Locale *l = list; l && l->language; l++) {
        char tag[32];
        SDL_snprintf(tag, sizeof tag, "%s%s%s", l->language, l->country ? "_" : "", l->country ? l->country : "");
        int k = gtn_lang_from_tag(tag);
        if (k >= 0) { found = (enum gtn_lang)k; break; }
    }
    SDL_free(list);
    return found;
}

void gtn_lang_apply(int choice)
{
    gtn_lang_set(choice > LANG_AUTO && choice < LANG_CHOICES ? (enum gtn_lang)(choice - 1) : gtn_lang_detect());
}

const char *gtn_lang_code(int choice)
{
    return choice > LANG_AUTO && choice < LANG_CHOICES ? codes[choice - 1] : "auto";
}

int gtn_lang_parse(const char *code)
{
    for (int l = 0; l < GTN_LANG_COUNT; l++)
        if (!strcmp(code, codes[l])) return l + 1;
    /* the launcher's common settings may say plain "zh" */
    return !strcmp(code, "zh") ? LANG_ZH : LANG_AUTO;
}

const char *gtn_lang_endonym(enum gtn_lang l) { return endonyms[l >= 0 && l < GTN_LANG_COUNT ? l : GTN_LANG_EN]; }

const char *gtn_tr(const char *en)
{
    if (current == GTN_LANG_EN || !en) return en;
    for (size_t i = 0; i < sizeof strings / sizeof *strings; i++)
        if (!strcmp(strings[i][0], en)) return strings[i][current] ? strings[i][current] : en;
    return en;
}

const char *gtn_tr_special(int sb)
{
    if (current != GTN_LANG_EN && sb >= 0 && sb < TN_SB_COUNT && specials[current][sb]) return specials[current][sb];
    return tn_sb_name(sb);
}

/* Matches line against a template with at most one %s; the capture goes to cap. */
static int match(const char *tpl, const char *line, char *cap, size_t n)
{
    const char *hole = strstr(tpl, "%s");
    if (!hole) return !strcmp(tpl, line) && (cap[0] = 0, 1);
    size_t pre = (size_t)(hole - tpl), post = strlen(hole + 2), len = strlen(line);
    if (len < pre + post + 1 || strncmp(line, tpl, pre) || strcmp(line + len - post, hole + 2)) return 0;
    snprintf(cap, n, "%.*s", (int)(len - pre - post), line + pre);
    return 1;
}

static int special_named(const char *line, size_t *len)
{
    for (int sb = 0; sb < TN_SB_COUNT; sb++) {
        size_t k = strlen(tn_sb_name(sb));
        if (!strncmp(line, tn_sb_name(sb), k) && line[k] == ' ') { *len = k; return sb; }
    }
    return -1;
}

void gtn_tr_log(const char *line, char *out, size_t n)
{
    char cap[256];
    if (current != GTN_LANG_EN) {
        for (size_t i = 0; i < sizeof templates / sizeof *templates; i++)
            if (match(templates[i][0], line, cap, sizeof cap)) {
                snprintf(out, n, templates[i][current], cap);
                return;
            }
        /* "<special> on <nick> by <nick|server>" and "<special> to All by <nick|server>" */
        size_t k = 0;
        int sb = special_named(line, &k);
        const char *by = sb >= 0 ? strstr(line + k, " by ") : NULL;
        if (sb >= 0 && by) {
            for (const char *later; (later = strstr(by + 4, " by ")); ) by = later;
            const char *from = by + 4;
            if (!strcmp(from, "server")) from = server_word[current];
            const char *rest = line + k;
            if (!strncmp(rest, " to All by ", 11)) {
                snprintf(out, n, attack_all[current], gtn_tr_special(sb), from);
                return;
            }
            if (!strncmp(rest, " on ", 4) && by > rest + 4) {
                snprintf(out, n, attack_on[current], gtn_tr_special(sb), (int)(by - rest - 4), rest + 4, from);
                return;
            }
        }
    }
    snprintf(out, n, "%s", line);
}

int gtn_i18n_count(void) { return (int)(sizeof strings / sizeof *strings); }
const char *gtn_i18n_key(int i) { return strings[i][0]; }
const char *gtn_i18n_value(int i, enum gtn_lang l) { return strings[i][l]; }
