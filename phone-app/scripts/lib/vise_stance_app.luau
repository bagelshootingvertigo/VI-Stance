--!nonstrict
-- vise_stance_app.luau: the "Stance" phone app for VI-Stance (github.com/embrayage/VI-Stance, MIT).
--
-- An app on the in-game phone in the style of an air-suspension controller: ride height front and
-- rear with a car that rises and drops on the display, three presets (tap: go, hold: save), camber
-- and track, wheel size and width, VI-Stance's automatic stopped / driving / parked mode and the
-- car's profile. Everything VI-Stance's F6 panel offers, except the keyboard binds for presets.
-- 0.4.0: it runs beside the F6 panel, in the panel's script (see ui/vi_stance.luau), and F6 keeps working.
-- 0.5.0: which of its parts it offers is switched in the game's Settings, tab "Mod settings" (section "Stance phone app"):
-- camber and wheel width are off at first, as they are usually set with F6.
--
-- It talks to the VI-Stance plugin exactly as that plugin's own panel does, so the plugin stays as
-- it is: its status block is read with vise.memory.read (512 bytes, protocol 4), its commands are
-- written to the panel script's store (see ui/vi_stance.luau). It is drawn into the phone's display
-- like the Trailer Hoes app (a render target of ours on the phone in the hand, VISE's UI kit
-- drawing), else over the phone on the screen.
--
-- Needs VISE 0.5.0 (vise.gameui.phone.app_poll, vise.memory), VI-Stance 0.8.1-alpha.1 (status
-- protocol 4) and VISE's scripts/lib/ui_kit_draw.luau with ui_kit_font.luau and ui_kit_atlas.png.

local Draw = require("ui_kit_draw")
-- 0.3.0: the side view of each car of the game, rendered once from its own model (see
-- tools/carpics): { atlas, column, row, centre y, centre z, pixels per metre } by model hash.
local okc, CARS = pcall(require, "vise_stance_cars")
if not okc or type(CARS) ~= "table" or type(CARS.cars) ~= "table" then
    CARS = nil
end
-- 0.3.3: the game's wheel-slot mod items and their rim models (tools/carpics/rims_table.py)
local okr, RIMS = pcall(require, "vise_stance_rims")
if not okr or type(RIMS) ~= "table" or type(RIMS.items) ~= "table" then
    RIMS = nil
end
-- 0.3.7: each rim model's face-on picture (tools/carpics/pack_rims.py)
local okp, RIMPICS = pcall(require, "vise_stance_rimpics")
if not okp or type(RIMPICS) ~= "table" or type(RIMPICS.rims) ~= "table" then
    RIMPICS = nil
end

local App = {}
App.VERSION = "0.5.0"
App.PROTOCOL = 4
App.MAGIC = 0x56535436

-- ------------------------------------------------------------------ words

local LANGS: { [string]: { [string]: string } } = {}

LANGS.en = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance is not running", no_car = "Get in a four-wheel car", waiting = "Waiting for the car...",
    ready = "Ready", moving_pct = "Moving %d%%",
    front = "Front", rear = "Rear", both = "Both", f = "F", r = "R",
    height_f = "Height front", height_r = "Height rear", camber_f = "Camber front", camber_r = "Camber rear",
    track_f = "Track front", track_r = "Track rear", size_f = "Wheel size front", size_r = "Wheel size rear",
    width_f = "Wheel width front", width_r = "Wheel width rear",
    preset = "Preset %d", empty = "empty", hold_hint = "Tap: go   Hold: save",
    chassis = "Chassis", wheels = "Wheels", auto = "Automatic", profile = "Profile",
    auto_on = "Automatic: on", auto_off = "Automatic: off",
    moving = "Driving: %s", stopped = "Stopped: %s", parked = "Parked: %s", off = "off",
    order_all = "All four", order_front = "Front first", order_rear = "Rear first",
    duration = "Time", state = "State: %s",
    st_wait = "waiting", st_stopped = "stopped", st_moving = "driving", st_parked = "parked (engine off)",
    manual = "Manual until the next stop or start",
    save = "Save profile", load = "Reload profile", reset_all = "Reset all", erase = "Delete profile",
    erase_ask = "Again: delete profile and presets",
    hint_value = "Left/Right: adjust   A: zero", hint_time = "Left: faster   Right: slower",
    hint_hold = "Hold A to save this preset", hint_button = "A: choose   B: back",
    fb_saved = "Profile saved", fb_loaded = "Profile reloaded", fb_none = "No saved profile for this car",
    fb_reset = "All settings reset", fb_erased = "Profile deleted", fb_pre_saved = "Preset %s saved",
    fb_pre_go = "Moving to preset %s", fb_pre_done = "Preset reached", fb_air = "Automatic saved",
    fb_pre_first = "Save this preset first", fb_auto_first = "Save the driving, stopped and parked presets first",
    fb_changed = "Car changed: action ignored", fb_refused = "That change did not work",
    fb_geo = "The car is not ready yet", busy = "One moment...", need_car = "Get in a supported car first",
    part_camber = "Camber", part_track = "Track", part_size = "Wheel size", part_rim = "Wheel width", pad_order = "Order", pad_stand = "Standing", pad_reset = "Reset", w_on = "on", pad_auto = "Auto", k_onoff = "On/Off", k_drive = "Driving", k_stop = "Stopped", k_park = "Parked", k_save = "Save", k_load = "Reload", k_reset = "Reset all", k_erase = "Delete", k_sure = "Sure?",
    part_air = "Air", part_height = "Height", part_geometry = "Camber & track", part_flow = "Sequence", hint_badge = "A or Left/Right: next part   B: close", set_section = "Stance phone app",
    menu = "Menu", hint_key = "A: press (hold: keep going)   Left/Right: adjust", scanning = "Measuring the car...",
}

LANGS.de = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance läuft nicht", no_car = "Steig in ein Auto mit vier Rädern", waiting = "Warte auf das Auto...",
    ready = "Bereit", moving_pct = "Fährt %d%%",
    front = "Vorne", rear = "Hinten", both = "Beide", f = "V", r = "H",
    height_f = "Höhe vorne", height_r = "Höhe hinten", camber_f = "Sturz vorne", camber_r = "Sturz hinten",
    track_f = "Spur vorne", track_r = "Spur hinten", size_f = "Radgröße vorne", size_r = "Radgröße hinten",
    width_f = "Radbreite vorne", width_r = "Radbreite hinten",
    preset = "Preset %d", empty = "leer", hold_hint = "Tippen: fahren   Halten: speichern",
    chassis = "Fahrwerk", wheels = "Räder", auto = "Automatik", profile = "Profil",
    auto_on = "Automatik: an", auto_off = "Automatik: aus",
    moving = "Fahren: %s", stopped = "Stehen: %s", parked = "Geparkt: %s", off = "aus",
    order_all = "Alle vier", order_front = "Vorne zuerst", order_rear = "Hinten zuerst",
    duration = "Dauer", state = "Zustand: %s",
    st_wait = "wartet", st_stopped = "steht", st_moving = "fährt", st_parked = "geparkt (Motor aus)",
    manual = "Manuell bis zum nächsten Halt oder Start",
    save = "Profil speichern", load = "Profil neu laden", reset_all = "Alles zurücksetzen", erase = "Profil löschen",
    erase_ask = "Nochmal: Profil und Presets löschen",
    hint_value = "Links/Rechts: ändern   A: auf null", hint_time = "Links: schneller   Rechts: langsamer",
    hint_hold = "A halten speichert dieses Preset", hint_button = "A: wählen   B: zurück",
    fb_saved = "Profil gespeichert", fb_loaded = "Profil neu geladen", fb_none = "Kein Profil für dieses Auto",
    fb_reset = "Alles zurückgesetzt", fb_erased = "Profil gelöscht", fb_pre_saved = "Preset %s gespeichert",
    fb_pre_go = "Fahre Preset %s an", fb_pre_done = "Preset erreicht", fb_air = "Automatik gespeichert",
    fb_pre_first = "Speichere dieses Preset zuerst", fb_auto_first = "Erst die Presets für Fahren, Stehen und Geparkt speichern",
    fb_changed = "Auto gewechselt: nicht ausgeführt", fb_refused = "Das ging nicht",
    fb_geo = "Das Auto ist noch nicht bereit", busy = "Moment...", need_car = "Steig zuerst in ein passendes Auto",
    part_camber = "Sturz", part_track = "Spur", part_size = "Radgröße", part_rim = "Radbreite", pad_order = "Reihenfolge", pad_stand = "Stillstand", pad_reset = "Reset", w_on = "an", pad_auto = "Auto", k_onoff = "An/Aus", k_drive = "Fahren", k_stop = "Stehen", k_park = "Parken", k_save = "Speichern", k_load = "Neu laden", k_reset = "Alles zurück", k_erase = "Löschen", k_sure = "Sicher?",
    part_air = "Luft", part_height = "Höhe", part_geometry = "Sturz & Spur", part_flow = "Ablauf", hint_badge = "A oder Links/Rechts: weiterschalten   B: schließen", set_section = "Stance-Handy-App",
    menu = "Menü", hint_key = "A: drücken (halten: weiter)   Links/Rechts: ändern", scanning = "Vermesse das Auto...",
}

LANGS.fr = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance ne tourne pas", no_car = "Monte dans une voiture à quatre roues", waiting = "En attente de la voiture...",
    ready = "Prêt", moving_pct = "En mouvement %d%%",
    front = "Avant", rear = "Arrière", both = "Les deux", f = "AV", r = "AR",
    height_f = "Hauteur avant", height_r = "Hauteur arrière", camber_f = "Carrossage avant", camber_r = "Carrossage arrière",
    track_f = "Voie avant", track_r = "Voie arrière", size_f = "Taille roue avant", size_r = "Taille roue arrière",
    width_f = "Largeur roue avant", width_r = "Largeur roue arrière",
    preset = "Preset %d", empty = "vide", hold_hint = "Appui: aller   Maintenir: enregistrer",
    chassis = "Châssis", wheels = "Roues", auto = "Automatique", profile = "Profil",
    auto_on = "Automatique: oui", auto_off = "Automatique: non",
    moving = "En route: %s", stopped = "À l'arrêt: %s", parked = "Garé: %s", off = "non",
    order_all = "Les quatre", order_front = "Avant d'abord", order_rear = "Arrière d'abord",
    duration = "Durée", state = "État: %s",
    st_wait = "attente", st_stopped = "à l'arrêt", st_moving = "en route", st_parked = "garé (moteur coupé)",
    manual = "Manuel jusqu'au prochain arrêt ou départ",
    save = "Enregistrer le profil", load = "Recharger le profil", reset_all = "Tout réinitialiser", erase = "Supprimer le profil",
    erase_ask = "Encore: supprimer profil et presets",
    hint_value = "Gauche/Droite: régler   A: zéro", hint_time = "Gauche: plus vite   Droite: plus lent",
    hint_hold = "Maintiens A pour enregistrer", hint_button = "A: choisir   B: retour",
    fb_saved = "Profil enregistré", fb_loaded = "Profil rechargé", fb_none = "Aucun profil pour cette voiture",
    fb_reset = "Tout réinitialisé", fb_erased = "Profil supprimé", fb_pre_saved = "Preset %s enregistré",
    fb_pre_go = "Vers le preset %s", fb_pre_done = "Preset atteint", fb_air = "Automatique enregistré",
    fb_pre_first = "Enregistre d'abord ce preset", fb_auto_first = "Enregistre d'abord les presets route, arrêt et garé",
    fb_changed = "Voiture changée: action ignorée", fb_refused = "Ce réglage n'a pas marché",
    fb_geo = "La voiture n'est pas encore prête", busy = "Un instant...", need_car = "Monte d'abord dans une voiture compatible",
    part_camber = "Carrossage", part_track = "Voie", part_size = "Taille roue", part_rim = "Largeur roue", pad_order = "Ordre", pad_stand = "Arrêt", pad_reset = "Réinit.", w_on = "oui", pad_auto = "Auto", k_onoff = "Oui/Non", k_drive = "En route", k_stop = "Arrêt", k_park = "Garé", k_save = "Enregistrer", k_load = "Recharger", k_reset = "Tout réinit.", k_erase = "Supprimer", k_sure = "Sûr ?",
    part_air = "Air", part_height = "Hauteur", part_geometry = "Carrossage & voie", part_flow = "Déroulement", hint_badge = "A ou Gauche/Droite : partie suivante   B : fermer", set_section = "App téléphone Stance",
    menu = "Menu", hint_key = "A : appuyer (maintenir : continuer)   Gauche/Droite : régler", scanning = "Mesure de la voiture...",
}

LANGS.es = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance no está activo", no_car = "Sube a un coche de cuatro ruedas", waiting = "Esperando al coche...",
    ready = "Listo", moving_pct = "Moviendo %d%%",
    front = "Delante", rear = "Detrás", both = "Ambos", f = "D", r = "T",
    height_f = "Altura delante", height_r = "Altura detrás", camber_f = "Caída delante", camber_r = "Caída detrás",
    track_f = "Vía delante", track_r = "Vía detrás", size_f = "Tamaño rueda del.", size_r = "Tamaño rueda tras.",
    width_f = "Ancho rueda del.", width_r = "Ancho rueda tras.",
    preset = "Preset %d", empty = "vacío", hold_hint = "Pulsar: ir   Mantener: guardar",
    chassis = "Suspensión", wheels = "Ruedas", auto = "Automático", profile = "Perfil",
    auto_on = "Automático: sí", auto_off = "Automático: no",
    moving = "En marcha: %s", stopped = "Parado: %s", parked = "Aparcado: %s", off = "no",
    order_all = "Las cuatro", order_front = "Delante primero", order_rear = "Detrás primero",
    duration = "Tiempo", state = "Estado: %s",
    st_wait = "esperando", st_stopped = "parado", st_moving = "en marcha", st_parked = "aparcado (motor apagado)",
    manual = "Manual hasta la próxima parada o arranque",
    save = "Guardar perfil", load = "Recargar perfil", reset_all = "Restablecer todo", erase = "Borrar perfil",
    erase_ask = "Otra vez: borrar perfil y presets",
    hint_value = "Izq./Der.: ajustar   A: cero", hint_time = "Izq.: más rápido   Der.: más lento",
    hint_hold = "Mantén A para guardar", hint_button = "A: elegir   B: atrás",
    fb_saved = "Perfil guardado", fb_loaded = "Perfil recargado", fb_none = "No hay perfil para este coche",
    fb_reset = "Todo restablecido", fb_erased = "Perfil borrado", fb_pre_saved = "Preset %s guardado",
    fb_pre_go = "Yendo al preset %s", fb_pre_done = "Preset alcanzado", fb_air = "Automático guardado",
    fb_pre_first = "Guarda primero este preset", fb_auto_first = "Guarda primero los presets de marcha, parado y aparcado",
    fb_changed = "Coche cambiado: acción ignorada", fb_refused = "Ese cambio no funcionó",
    fb_geo = "El coche aún no está listo", busy = "Un momento...", need_car = "Sube primero a un coche compatible",
    part_camber = "Caída", part_track = "Vía", part_size = "Tamaño rueda", part_rim = "Ancho rueda", pad_order = "Orden", pad_stand = "Detenido", pad_reset = "Reinicio", w_on = "sí", pad_auto = "Auto", k_onoff = "Sí/No", k_drive = "En marcha", k_stop = "Parado", k_park = "Aparcado", k_save = "Guardar", k_load = "Recargar", k_reset = "Todo", k_erase = "Borrar", k_sure = "¿Seguro?",
    part_air = "Aire", part_height = "Altura", part_geometry = "Caída y vía", part_flow = "Secuencia", hint_badge = "A o Izq./Der.: siguiente parte   B: cerrar", set_section = "App de teléfono Stance",
    menu = "Menú", hint_key = "A: pulsar (mantener: seguir)   Izq./Der.: ajustar", scanning = "Midiendo el coche...",
}

LANGS.it = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance non è attivo", no_car = "Sali su un'auto a quattro ruote", waiting = "In attesa dell'auto...",
    ready = "Pronto", moving_pct = "In movimento %d%%",
    front = "Davanti", rear = "Dietro", both = "Entrambi", f = "A", r = "P",
    height_f = "Altezza anteriore", height_r = "Altezza posteriore", camber_f = "Campanatura ant.", camber_r = "Campanatura post.",
    track_f = "Carreggiata ant.", track_r = "Carreggiata post.", size_f = "Misura ruota ant.", size_r = "Misura ruota post.",
    width_f = "Larghezza ruota ant.", width_r = "Larghezza ruota post.",
    preset = "Preset %d", empty = "vuoto", hold_hint = "Tocca: vai   Tieni: salva",
    chassis = "Assetto", wheels = "Ruote", auto = "Automatico", profile = "Profilo",
    auto_on = "Automatico: sì", auto_off = "Automatico: no",
    moving = "In marcia: %s", stopped = "Fermo: %s", parked = "Parcheggiato: %s", off = "no",
    order_all = "Tutte e quattro", order_front = "Prima davanti", order_rear = "Prima dietro",
    duration = "Durata", state = "Stato: %s",
    st_wait = "in attesa", st_stopped = "fermo", st_moving = "in marcia", st_parked = "parcheggiato (motore spento)",
    manual = "Manuale fino alla prossima fermata o partenza",
    save = "Salva profilo", load = "Ricarica profilo", reset_all = "Azzera tutto", erase = "Elimina profilo",
    erase_ask = "Ancora: elimina profilo e preset",
    hint_value = "Sinistra/Destra: regola   A: zero", hint_time = "Sinistra: più veloce   Destra: più lento",
    hint_hold = "Tieni A per salvare", hint_button = "A: scegli   B: indietro",
    fb_saved = "Profilo salvato", fb_loaded = "Profilo ricaricato", fb_none = "Nessun profilo per questa auto",
    fb_reset = "Tutto azzerato", fb_erased = "Profilo eliminato", fb_pre_saved = "Preset %s salvato",
    fb_pre_go = "Verso il preset %s", fb_pre_done = "Preset raggiunto", fb_air = "Automatico salvato",
    fb_pre_first = "Salva prima questo preset", fb_auto_first = "Salva prima i preset marcia, fermo e parcheggio",
    fb_changed = "Auto cambiata: azione ignorata", fb_refused = "Questa modifica non è riuscita",
    fb_geo = "L'auto non è ancora pronta", busy = "Un attimo...", need_car = "Sali prima su un'auto compatibile",
    part_camber = "Campanatura", part_track = "Carreggiata", part_size = "Misura ruota", part_rim = "Larghezza ruota", pad_order = "Ordine", pad_stand = "Sosta", pad_reset = "Reset", w_on = "sì", pad_auto = "Auto", k_onoff = "Sì/No", k_drive = "Marcia", k_stop = "Fermo", k_park = "Parcheggio", k_save = "Salva", k_load = "Ricarica", k_reset = "Azzera", k_erase = "Elimina", k_sure = "Sicuro?",
    part_air = "Aria", part_height = "Altezza", part_geometry = "Campanatura e carreggiata", part_flow = "Sequenza", hint_badge = "A o Sinistra/Destra: parte successiva   B: chiudi", set_section = "App telefono Stance",
    menu = "Menu", hint_key = "A: premi (tieni: continua)   Sinistra/Destra: regola", scanning = "Misuro l'auto...",
}

LANGS.pt = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance não está ativo", no_car = "Entra num carro de quatro rodas", waiting = "À espera do carro...",
    ready = "Pronto", moving_pct = "A mover %d%%",
    front = "Frente", rear = "Trás", both = "Ambos", f = "F", r = "T",
    height_f = "Altura frente", height_r = "Altura trás", camber_f = "Cambagem frente", camber_r = "Cambagem trás",
    track_f = "Bitola frente", track_r = "Bitola trás", size_f = "Roda frente", size_r = "Roda trás",
    width_f = "Largura roda frente", width_r = "Largura roda trás",
    preset = "Preset %d", empty = "vazio", hold_hint = "Toque: ir   Segurar: guardar",
    chassis = "Suspensão", wheels = "Rodas", auto = "Automático", profile = "Perfil",
    auto_on = "Automático: sim", auto_off = "Automático: não",
    moving = "A andar: %s", stopped = "Parado: %s", parked = "Estacionado: %s", off = "não",
    order_all = "As quatro", order_front = "Frente primeiro", order_rear = "Trás primeiro",
    duration = "Tempo", state = "Estado: %s",
    st_wait = "à espera", st_stopped = "parado", st_moving = "a andar", st_parked = "estacionado (motor desligado)",
    manual = "Manual até à próxima paragem ou partida",
    save = "Guardar perfil", load = "Recarregar perfil", reset_all = "Repor tudo", erase = "Apagar perfil",
    erase_ask = "De novo: apagar perfil e presets",
    hint_value = "Esq./Dir.: ajustar   A: zero", hint_time = "Esq.: mais rápido   Dir.: mais lento",
    hint_hold = "Segura A para guardar", hint_button = "A: escolher   B: voltar",
    fb_saved = "Perfil guardado", fb_loaded = "Perfil recarregado", fb_none = "Sem perfil para este carro",
    fb_reset = "Tudo reposto", fb_erased = "Perfil apagado", fb_pre_saved = "Preset %s guardado",
    fb_pre_go = "A ir para o preset %s", fb_pre_done = "Preset atingido", fb_air = "Automático guardado",
    fb_pre_first = "Guarda primeiro este preset", fb_auto_first = "Guarda primeiro os presets a andar, parado e estacionado",
    fb_changed = "Carro mudou: ação ignorada", fb_refused = "Essa mudança não funcionou",
    fb_geo = "O carro ainda não está pronto", busy = "Um momento...", need_car = "Entra primeiro num carro compatível",
    part_camber = "Cambagem", part_track = "Bitola", part_size = "Tamanho roda", part_rim = "Largura roda", pad_order = "Ordem", pad_stand = "Paragem", pad_reset = "Repor", w_on = "sim", pad_auto = "Auto", k_onoff = "Sim/Não", k_drive = "A andar", k_stop = "Parado", k_park = "Estacionado", k_save = "Guardar", k_load = "Recarregar", k_reset = "Repor tudo", k_erase = "Apagar", k_sure = "Certeza?",
    part_air = "Ar", part_height = "Altura", part_geometry = "Camber e via", part_flow = "Sequência", hint_badge = "A ou Esq./Dir.: parte seguinte   B: fechar", set_section = "App de telefone Stance",
    menu = "Menu", hint_key = "A: premir (manter: continuar)   Esq./Dir.: ajustar", scanning = "A medir o carro...",
}

LANGS.pl = {
    app = "Stance", tagline = "AIR CONTROL",
    offline = "VI-Stance nie działa", no_car = "Wsiądź do auta z czterema kołami", waiting = "Czekam na auto...",
    ready = "Gotowe", moving_pct = "Ruch %d%%",
    front = "Przód", rear = "Tył", both = "Oba", f = "P", r = "T",
    height_f = "Wysokość przód", height_r = "Wysokość tył", camber_f = "Pochylenie przód", camber_r = "Pochylenie tył",
    track_f = "Rozstaw przód", track_r = "Rozstaw tył", size_f = "Rozmiar koła przód", size_r = "Rozmiar koła tył",
    width_f = "Szerokość koła przód", width_r = "Szerokość koła tył",
    preset = "Preset %d", empty = "pusty", hold_hint = "Dotknij: jedź   Przytrzymaj: zapisz",
    chassis = "Zawieszenie", wheels = "Koła", auto = "Automatyka", profile = "Profil",
    auto_on = "Automatyka: wł.", auto_off = "Automatyka: wył.",
    moving = "Jazda: %s", stopped = "Postój: %s", parked = "Parking: %s", off = "wył.",
    order_all = "Wszystkie", order_front = "Najpierw przód", order_rear = "Najpierw tył",
    duration = "Czas", state = "Stan: %s",
    st_wait = "czekam", st_stopped = "postój", st_moving = "jazda", st_parked = "parking (silnik wył.)",
    manual = "Ręcznie do następnego postoju lub startu",
    save = "Zapisz profil", load = "Wczytaj profil", reset_all = "Zresetuj wszystko", erase = "Usuń profil",
    erase_ask = "Jeszcze raz: usuń profil i presety",
    hint_value = "Lewo/Prawo: zmień   A: zero", hint_time = "Lewo: szybciej   Prawo: wolniej",
    hint_hold = "Przytrzymaj A, by zapisać", hint_button = "A: wybierz   B: wstecz",
    fb_saved = "Profil zapisany", fb_loaded = "Profil wczytany", fb_none = "Brak profilu dla tego auta",
    fb_reset = "Wszystko zresetowane", fb_erased = "Profil usunięty", fb_pre_saved = "Preset %s zapisany",
    fb_pre_go = "Jadę do presetu %s", fb_pre_done = "Preset osiągnięty", fb_air = "Automatyka zapisana",
    fb_pre_first = "Najpierw zapisz ten preset", fb_auto_first = "Najpierw zapisz presety jazdy, postoju i parkingu",
    fb_changed = "Zmiana auta: pominięto", fb_refused = "Ta zmiana się nie udała",
    fb_geo = "Auto nie jest jeszcze gotowe", busy = "Chwila...", need_car = "Najpierw wsiądź do pasującego auta",
    part_camber = "Pochylenie", part_track = "Rozstaw", part_size = "Rozmiar koła", part_rim = "Szerokość koła", pad_order = "Kolejność", pad_stand = "Postój", pad_reset = "Reset", w_on = "wł.", pad_auto = "Auto", k_onoff = "Wł./Wył.", k_drive = "Jazda", k_stop = "Postój", k_park = "Parking", k_save = "Zapisz", k_load = "Wczytaj", k_reset = "Resetuj", k_erase = "Usuń", k_sure = "Na pewno?",
    part_air = "Powietrze", part_height = "Wysokość", part_geometry = "Pochylenie i rozstaw", part_flow = "Przebieg", hint_badge = "A lub Lewo/Prawo: następna część   B: zamknij", set_section = "Aplikacja Stance w telefonie",
    menu = "Menu", hint_key = "A: naciśnij (przytrzymaj: dalej)   Lewo/Prawo: zmień", scanning = "Mierzę auto...",
}

App.LANGS = LANGS
local lang = LANGS.en
App.language = "en"

function App.set_language(code: string): string
    if LANGS[code] == nil then
        code = "en"
    end
    lang = LANGS[code]
    App.language = code
    return code
end

function App.tr(key: string, ...: any): string
    local f = lang[key] or LANGS.en[key] or key
    if select("#", ...) == 0 then
        return f
    end
    return string.format(f, ...)
end
local tr = App.tr

local function joaat(s: string): number
    local h = 0
    for i = 1, #s do
        h = bit32.band(h + string.byte(string.lower(string.sub(s, i, i))), 0xFFFFFFFF)
        h = bit32.band(h + bit32.lshift(h, 10), 0xFFFFFFFF)
        h = bit32.bxor(h, bit32.rshift(h, 6))
    end
    h = bit32.band(h + bit32.lshift(h, 3), 0xFFFFFFFF)
    h = bit32.bxor(h, bit32.rshift(h, 11))
    return bit32.band(h + bit32.lshift(h, 15), 0xFFFFFFFF)
end
App.joaat = joaat

-- GTA VI reports the hash of a language code; GTA V reported a number (as in Trailer Hoes).
local LANG_HASHES: { [number]: string } = {}
for _, pair in { { "en", "en" }, { "fr", "fr" }, { "de", "de" }, { "it", "it" }, { "es", "es" }, { "es-mx", "es" },
    { "mx", "es" }, { "pt", "pt" }, { "pt-br", "pt" }, { "br", "pt" }, { "pl", "pl" } } do
    LANG_HASHES[joaat(pair[1])] = pair[2]
end
local GAME_LANGS = { [0] = "en", [1] = "fr", [2] = "de", [3] = "it", [4] = "es", [5] = "pt", [6] = "pl", [11] = "es" }
function App.language_from_game(n: any): string
    if type(n) ~= "number" then
        return "en"
    end
    return LANG_HASHES[n % 4294967296] or GAME_LANGS[n] or "en"
end

-- Letters VISE's UI kit font (Roboto, cut to a few Latin-1 letters) does not have (Trailer Hoes 0.4.4).
local PLAIN: { [string]: string } = {
    ["ß"] = "ss", ["Ä"] = "Ae", ["Ö"] = "Oe", ["Ü"] = "Ue",
    ["á"] = "a", ["â"] = "a", ["ã"] = "a", ["Á"] = "A", ["À"] = "A", ["Â"] = "A", ["Ã"] = "A",
    ["ê"] = "e", ["ë"] = "e", ["É"] = "E", ["È"] = "E", ["Ê"] = "E",
    ["í"] = "i", ["ì"] = "i", ["î"] = "i", ["ï"] = "i", ["Í"] = "I", ["Ì"] = "I",
    ["ó"] = "o", ["ò"] = "o", ["ô"] = "o", ["õ"] = "o", ["Ó"] = "O", ["Ò"] = "O", ["Ô"] = "O", ["Õ"] = "O",
    ["ú"] = "u", ["ù"] = "u", ["û"] = "u", ["Ú"] = "U", ["Ù"] = "U",
    ["Ç"] = "C", ["Ñ"] = "N", ["¿"] = "", ["¡"] = "", ["«"] = "\"", ["»"] = "\"",
    ["ą"] = "a", ["ć"] = "c", ["ę"] = "e", ["ł"] = "l", ["ń"] = "n", ["ś"] = "s", ["ź"] = "z", ["ż"] = "z",
    ["Ą"] = "A", ["Ć"] = "C", ["Ę"] = "E", ["Ł"] = "L", ["Ń"] = "N", ["Ś"] = "S", ["Ź"] = "Z", ["Ż"] = "Z",
}
function App.plain(s: string): string
    return (string.gsub(s, "[\xC2-\xC5][\x80-\xBF]", PLAIN))
end

-- VI-Stance's own messages (English, in its status block) in the app's words; nil: not shown.
local FEEDBACK: { { string } } = {
    { "^Profile saved", "fb_saved" }, { "^Profile reloaded", "fb_loaded" },
    { "^No saved profile", "fb_none" }, { "^All ten settings reset", "fb_reset" },
    { "^Profile deleted", "fb_erased" }, { "^Airfit preset (%d) saved", "fb_pre_saved" },
    { "^Moving to Airfit preset (%d)", "fb_pre_go" }, { "^Airfit preset reached", "fb_pre_done" },
    { "^Airfit settings saved", "fb_air" }, { "^Save this Airfit preset first", "fb_pre_first" },
    { "^Save the selected moving", "fb_auto_first" }, { "^Vehicle changed", "fb_changed" },
    { "^Change could not be applied", "fb_refused" }, { "^Geometry not applied", "fb_geo" },
    { "^Enter a supported vehicle", "need_car" },
}
local QUIET = { "^Setting updated", "^Settings applied", "^Ready", "^Waiting for vehicle", "^Preset key",
    "^Binding capture", "^Press a preset key" }
function App.feedback_text(fb: string): string?
    if fb == "" then
        return nil
    end
    for _, q in QUIET do
        if string.find(fb, q) then
            return nil
        end
    end
    for _, m in FEEDBACK do
        local a, _, cap = string.find(fb, m[1])
        if a then
            return if cap then tr(m[2], cap) else tr(m[2])
        end
    end
    return fb -- an unknown message: as VI-Stance words it
end

-- ------------------------------------------------------------------ VI-Stance's status block

local function text_at(b: buffer, at: number, len: number): string
    return (string.gsub(buffer.readstring(b, at, len), "%z.*", ""))
end

-- The status block as VI-Stance 0.8.1 writes it (protocol 4, 512 bytes), or nil while it is being
-- written, from another session or of another layout. `after` is the revision read again after.
function App.parse(b: buffer?, session: string, after: buffer?): any
    if b == nil or buffer.len(b) < 512 then
        return nil
    end
    local rev = buffer.readu32(b, 0)
    if rev % 2 ~= 0 or buffer.readu32(b, 4) ~= App.MAGIC or buffer.readu32(b, 8) ~= App.PROTOCOL
        or text_at(b, 52, 16) ~= session then
        return nil
    end
    if after == nil or buffer.len(after) < 4 or buffer.readu32(after, 0) ~= rev then
        return nil
    end
    local flags = buffer.readu32(b, 12)
    local v = {}
    for i = 1, 6 do
        v[i] = buffer.readi32(b, 20 + (i - 1) * 4)
    end
    local air_flags = buffer.readu32(b, 256)
    local s = {
        online = bit32.band(flags, 1) ~= 0,
        selected = bit32.band(flags, 2) ~= 0,
        loaded = bit32.band(flags, 4) ~= 0,
        applied = bit32.band(flags, 8) ~= 0,
        ack = buffer.readu32(b, 16),
        generation = string.format("%08x%08x", buffer.readu32(b, 48), buffer.readu32(b, 44)),
        plate = text_at(b, 68, 9),
        feedback = text_at(b, 96, 128),
        -- by command name
        front_height = v[1], front_camber = v[2], front_width = v[3],
        rear_height = v[4], rear_camber = v[5], rear_width = v[6],
        front_diameter = buffer.readi32(b, 224), front_wheel_width = buffer.readi32(b, 228),
        rear_diameter = buffer.readi32(b, 232), rear_wheel_width = buffer.readi32(b, 236),
        air = {
            automatic = bit32.band(air_flags, 1) ~= 0,
            transition = bit32.band(air_flags, 4) ~= 0,
            manual = bit32.band(air_flags, 8) ~= 0,
            order = buffer.readi32(b, 260), -- 0 all four, 1 front first, 2 rear first
            duration = buffer.readi32(b, 264), -- ms
            moving = buffer.readi32(b, 268), -- 1..3
            stopped = buffer.readi32(b, 272), -- 1..3
            active = buffer.readi32(b, 276), -- 0 none, 1..3
            mask = buffer.readu32(b, 280), -- saved presets
            progress = buffer.readi32(b, 288), -- 0..1000
            parked = buffer.readi32(b, 432), -- 0 off, 1..3
            motion = buffer.readi32(b, 436), -- 0 unknown, 1 stopped, 2 moving, 3 parked
            presets = {},
        },
    }
    for i = 1, 3 do
        local p = {}
        for j = 1, 6 do
            p[j] = buffer.readi32(b, 296 + (i - 1) * 24 + (j - 1) * 4)
        end
        s.air.presets[i] = { saved = bit32.band(s.air.mask, bit32.lshift(1, i - 1)) ~= 0, front = p[1], rear = p[4] }
    end
    return s
end

-- ------------------------------------------------------------------ values

local function signed(n: number, unit: string): string
    if n > 0 then
        return "+" .. n .. unit
    end
    return tostring(n) .. unit
end

-- name -> label key, how its value reads, its range (for the bar) and its zero
local VALUES = {
    front_height = { "height_f", "mm", -200, 200, 0 }, rear_height = { "height_r", "mm", -200, 200, 0 },
    front_camber = { "camber_f", "deg", -150, 150, 0 }, rear_camber = { "camber_r", "deg", -150, 150, 0 },
    front_width = { "track_f", "mm", -200, 200, 0 }, rear_width = { "track_r", "mm", -200, 200, 0 },
    front_diameter = { "size_f", "%", 75, 120, 100 }, rear_diameter = { "size_r", "%", 75, 120, 100 },
    front_wheel_width = { "width_f", "%", 75, 150, 100 }, rear_wheel_width = { "width_r", "%", 75, 150, 100 },
}
App.VALUES = VALUES

function App.value_text(name: string, n: number?): string
    if n == nil then
        return "--"
    end
    local kind = VALUES[name][2]
    if kind == "deg" then
        local t = string.format("%.1f°", n / 10)
        return if n > 0 then "+" .. t else t
    elseif kind == "%" then
        return n .. "%"
    end
    return signed(n, " mm")
end

-- ------------------------------------------------------------------ the app

-- Natives called by hash (names the game's table may not hold at run time; VISE's 1.0.2.1 map).
local HASH = {
    ["HUD::SET_TEXT_RENDER_ID"] = "0xD72A98A81AAF321E",
    ["HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID"] = "0x92C93F43E72CA7D7",
    ["GRAPHICS::_ALLOCATE_RENDER_TARGET"] = "0x1C97BB4B57671734",
    ["GRAPHICS::_DEALLOCATE_RENDER_TARGET"] = "0xB349B42239365CDF",
    ["GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY"] = "0x8322B5196D98C143",
    ["HUD::_GET_ENTITY_RENDER_TARGET_ID"] = "0x05DB53CE80F94EE6",
    ["GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD"] = "0x3374F13934AF2850",
    ["GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION"] = "0xB7AE79EB148BBA50",
    ["VEHICLE::_IS_MOD_INSTALLED_ON_VEHICLE"] = "0x2A3EF9B7C56C783A",
    ["VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT"] = "0xAC7E989CA0303B7A",
    ["VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE"] = "0x5F92584040AFFA8B",
    ["ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS"] = "0x4F1ED7B7E7660CD7",
    ["LOCALIZATION::GET_CURRENT_LANGUAGE"] = "0x397CA033246E825A",
    ["PLAYER::GET_PLAYERS_LAST_VEHICLE"] = "0xF4F4E615D069188D",
}

-- The game's menu controls switched off while the app is open, so the phone underneath does not move
-- along (the list of Trailer Hoes: game menu, script pad and frontend families of up, down, left,
-- right, accept, back and Y, plus the phone button).
local BLOCK = {
    0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52,
    0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313,
    0x43DBF61F, 0x37933367, 0xC7B5340A, 0x308588E6, 0x22A3B800, 0x156F7119,
    0xD596CFB0, 0x771D6E13, 0x7C0162C0, 0x4CF871D0,
}

-- The phone's display in metres from the phone model's middle (left, right, bottom, top, depth) and
-- the render target the game's apps use (as in Trailer Hoes).
local FACE = { -0.0426, 0.0358, -0.0572, 0.0802, 0 }
local RT_W, RT_H = 690, 1206

-- Colours (0.2.0): an air-ride controller in the hand. A glossy black case, a grey bezel round a
-- dark screen, rubber round the keys, grey keys; white figures and a red accent.
local C = {
    case = { 8, 8, 10, 1 },
    case_hi = { 26, 26, 30, 1 },
    bezel = { 44, 45, 50, 1 },
    panel = { 26, 30, 38, 1 }, -- 0.3.11: a message's panel in the screen
    bg = { 12, 15, 20, 1 }, -- the screen
    panel = { 20, 24, 31, 1 },
    row = { 28, 33, 42, 1 },
    line = { 52, 58, 70, 1 },
    rubber = { 24, 25, 28, 1 },
    rubber_hi = { 34, 35, 39, 1 },
    key = { 84, 86, 92, 1 },
    key_hi = { 122, 124, 132, 1 },
    key_down = { 56, 58, 62, 1 },
    white = { 240, 244, 250, 1 },
    muted = { 140, 150, 166, 1 },
    accent = { 232, 44, 52, 1 },
    accent_dim = { 92, 22, 28, 1 },
    green = { 70, 220, 140, 1 },
    red = { 240, 84, 84, 1 },
    body = { 226, 230, 238, 1 },
    well = { 30, 34, 42, 1 },
    tire = { 46, 50, 58, 1 },
    rim = { 170, 178, 192, 1 },
    spokes = { 24, 28, 36, 1 },
    -- 0.3.8: the little LCD windows beside the keys, and the screen's lines
}

-- 0.4.1: up, down, left, right, A, B in all three of the game's families (game menu, script pad, frontend),
-- as VISE's own UI kit reads them: which family the game keeps mapped outside its own menus differs, and a pad
-- only the game reads (a DualSense) comes only through these.
local MENU = {
    { 0x911CB09E, 0x0DC15ADD, 0x6319DB71 }, { 0x4403F97F, 0xB1DA5574, 0x05CA7C52 },
    { 0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4 }, { 0x65F9EC5B, 0x82A9B758, 0xDEB34313 },
    { 0x43DBF61F, 0x37933367, 0xC7B5340A }, { 0x308588E6, 0x22A3B800, 0x156F7119 },
}
local FAMILY = { "game menu", "script pad", "frontend" }
local PADS = { "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "A", "B" }
local KEYS = { { 0x26 }, { 0x28 }, { 0x25 }, { 0x27 }, { 0x0D }, { 0x08, 0x1B } }
local UP, DOWN, LEFT, RIGHT, ACCEPT, BACK = 1, 2, 3, 4, 5, 6
local HOLD_SAVE = 0.8 -- seconds A is held on a preset to save it
-- 0.2.1: what the controller's lower part shows, one after the other (the badge goes on)
local PARTS = { "air", "camber", "track", "size", "rim", "auto", "flow", "profile" }
-- 0.4.2: a motorbike (VI-Stance 0.8.2 keeps it under the plate BIKE) has only its tire size and width
local BIKE_PARTS = { "size", "rim", "profile" }
-- 0.5.0: which parts the phone offers, switched in the game's Settings, tab Mod settings; camber and wheel width are
-- off at first (players set them with F6), every other part is on. Kept in the panel script's store.
local PART_DEFAULT = { air = true, camber = false, track = true, size = true, rim = false, auto = true, flow = true, profile = true }
-- the part's name under Mod settings: the badge's word, "Height" for the air part
local PART_LABEL = { air = "part_height", camber = "part_camber", track = "part_track", size = "part_size",
    rim = "part_rim", auto = "auto", flow = "part_flow", profile = "profile" }
App.PART_DEFAULT = PART_DEFAULT
App.PART_LABEL = PART_LABEL
App.PARTS = PARTS
App.HASH = HASH

function App.new(cfg: any): any
    local test: any = (vise :: any).test or {}
    local self: any = {}
    local clock = 0.0
    local said: { [string]: boolean } = {}

    local function log(msg: string)
        vise.log("vise_stance: " .. msg)
    end
    local function log_once(key: string, msg: string)
        if not said[key] then
            said[key] = true
            log(msg)
        end
    end

    local function call(name: string, sig: string, ...: any): (boolean, ...any)
        return pcall(vise.native.call, HASH[name] or name, sig, ...)
    end

    -- ---------------------------------------------------------- status and commands

    local state: any = nil -- the last good status block
    local stale = 0.0 -- seconds without a good one
    local pending: { any } = {}
    local next_id = 0
    local dirty = false

    -- 0.4.0: beside VI-Stance's F6 panel, in its script: the panel gives its queue (cfg.queue) and the
    -- app sends through it, so both work. Alone (cfg.load and cfg.send) it keeps its own queue.
    local queue = if type(cfg.queue) == "function" then cfg.queue else nil

    -- Commands of this plugin session not yet taken (after a script reload); others never replay.
    local stored = if queue then nil else cfg.load()
    if type(stored) == "table" then
        for _, r in stored do
            if type(r) == "table" and r.session == cfg.session and type(r.id) == "number" and #pending < 32 then
                next_id = math.max(next_id, r.id)
                table.insert(pending, r)
            end
        end
    end

    local function read_state()
        local b = cfg.read(cfg.address, 512)
        local s = App.parse(b, cfg.session, if b then cfg.read(cfg.address, 4) else nil)
        if s == nil then
            return
        end
        stale = 0
        state = s
        next_id = math.max(next_id, s.ack)
        local left = {}
        for _, r in pending do
            if r.id > s.ack then
                table.insert(left, r)
            end
        end
        if #left ~= #pending then
            pending = left
            dirty = true
        end
    end

    local function ready(): boolean
        return state ~= nil and stale < 1.5 and state.online and state.selected and state.loaded
    end

    local note_text, note_until = "", 0.0
    local function note(s: string)
        note_text, note_until = s, clock + 3.5
    end

    -- Queues one command; false (and a note) when VI-Stance can't take it now.
    local function send(command: string): boolean
        if not ready() then
            note(if state == nil or not state.online then tr("offline") else tr("need_car"))
            return false
        end
        if queue then
            if not queue(command) then
                note(tr("busy"))
                return false
            end
            return true
        end
        if #pending >= 30 then
            note(tr("busy"))
            return false
        end
        next_id = math.max(next_id, state.ack) + 1
        table.insert(pending, { id = next_id, session = cfg.session, generation = state.generation, command = command })
        dirty = true
        return true
    end
    self.send = send

    local function flush()
        if dirty then
            if cfg.send(if #pending > 0 then pending else nil) then
                dirty = false
            else
                log_once("send", "commands could not be written to the store; retrying")
            end
        end
    end

    -- ---------------------------------------------------------- pages

    local app = {
        open = false,
        mode = "phone", -- "phone": into the phone's display; "screen": over the phone on the screen
        page = "home",
        sel = { home = { 1, 1 } } :: { [string]: { number } },
        splash_until = 0.0,
        release = false,
        confirm_erase = 0.0,
        part = 1, -- 0.2.1: which of PARTS the controller's lower part shows
    }

    -- 0.4.2: the parts the controller offers for the vehicle in hand
    -- 0.5.0: the parts switched on under Mod settings. scripts/vise_stance_settings.luau owns those
    -- switches and keeps them in its own store (the panel script's store may hold only VI-Stance's
    -- commands: the plugin refuses any other field); it tells this app on VISE's event bus. Until it has
    -- answered, PART_DEFAULT.
    local offered: { [string]: boolean } = table.clone(PART_DEFAULT)
    local parts_heard = false
    local parts_asked = 0 -- how often the settings script was asked
    local parts_ask_at = 0.0
    local offered_list: { string }? = nil
    local offered_bike = false

    local function parts(): { string }
        local bike = state ~= nil and state.selected and state.plate == "BIKE"
        if offered_list == nil or bike ~= offered_bike then
            local list = {}
            for _, p in (if bike then BIKE_PARTS else PARTS) do
                if offered[p] then
                    table.insert(list, p)
                end
            end
            -- every part switched off: the profile part stays, so the app still shows the car
            offered_list = if #list > 0 then list else { "profile" }
            offered_bike = bike
        end
        local list = offered_list :: { string }
        if app.part > #list then
            app.part = 1
        end
        return list
    end

    local function value_row(name: string, label: string?): any
        local spec = VALUES[name]
        local n = if state then state[name] else nil
        return { kind = "value", name = name, label = label or tr(spec[1]), value = App.value_text(name, n), n = n,
            down = { name .. "_down" }, up = { name .. "_up" }, reset = { name .. "_reset" }, spec = spec }
    end

    local function slot_text(n: number): string
        return if n >= 1 and n <= 3 then tr("preset", n) else tr("off")
    end

    local function build(page: string): { any }
        local rows: { any } = {}
        local air = if state then state.air else nil
        if page == "home" then
            -- 0.2.0: the controller. The presets on the screen, below them the four keys (front up and
            -- down, the badge that opens the menu, rear up and down); left and right on a key adjust too.
            local items = {}
            for i = 1, 3 do
                local saved = air ~= nil and air.presets[i].saved
                table.insert(items, {
                    label = tostring(i), preset = i, saved = saved, active = air ~= nil and air.active == i,
                    act = function()
                        send("air_apply_" .. i)
                    end,
                    hold = function()
                        send("air_save_" .. i)
                    end,
                })
            end
            table.insert(rows, { kind = "presets", items = items })
            -- 0.2.1: the controller's lower part shows one of the PARTS, two rows over the badge and
            -- two under it; the badge (A, or left/right on it) goes to the next part. The screen with the
            -- car stays on top.
            -- 0.3.1: every part is the controller's: two pads of two grey keys, the badge between
            -- them, each pad's name on the left and its value on the right. Arrow keys step a value
            -- (held, they keep going); word keys do one thing, their state on the right.
            local part = parts()[app.part]
            local list: { any } = {}
            local function arrows(name: string, title: string, pad: number)
                for _, d in { 1, -1 } do
                    local r = value_row(name, title)
                    r.kind, r.dir, r.pad, r.rep = "key", d, pad, true
                    r.press = { if d > 0 then name .. "_up" else name .. "_down" }
                    table.insert(list, r)
                end
            end
            local function word(text: string, note: string, title: string, pad: number, act: () -> (), danger: boolean?)
                table.insert(list, { kind = "key", text = text, value = note, label = title, pad = pad, act = act,
                    danger = danger })
            end
            local AXLES = { air = "height", camber = "camber", track = "width", size = "diameter", rim = "wheel_width" }
            if AXLES[part] then
                arrows("front_" .. AXLES[part], tr("front"), 1)
                arrows("rear_" .. AXLES[part], tr("rear"), 2)
            elseif part == "auto" then
                local on = air ~= nil and air.automatic
                word(tr("k_onoff"), tr(if on then "w_on" else "off"), tr("pad_auto"), 1, function() send("air_auto") end)
                word(tr("k_drive"), slot_text(if air then air.moving else 0), tr("pad_auto"), 1, function() send("air_moving") end)
                word(tr("k_stop"), slot_text(if air then air.stopped else 0), tr("pad_stand"), 2, function() send("air_stopped") end)
                word(tr("k_park"), slot_text(if air then air.parked else 0), tr("pad_stand"), 2, function() send("air_parked") end)
            elseif part == "flow" then
                local ORDERS = { "air_order_all", "air_order_front", "air_order_rear" }
                local WORDS = { "order_all", "order_front", "order_rear" }
                local order = if air then air.order else 0
                for _, d in { 1, -1 } do
                    table.insert(list, { kind = "key", dir = d, pad = 1, label = tr("pad_order"), value = tr(WORDS[order + 1] or "order_all"),
                        press = { ORDERS[(order + d) % 3 + 1] }, up = { ORDERS[(order + 1) % 3 + 1] }, down = { ORDERS[(order + 2) % 3 + 1] } })
                end
                local ms = if air then air.duration else 2000
                for _, d in { 1, -1 } do
                    table.insert(list, { kind = "key", dir = d, pad = 2, rep = true, label = tr("duration"),
                        value = string.format("%.2f s", ms / 1000), n = ms, time = true,
                        press = { if d > 0 then "air_slower" else "air_faster" }, up = { "air_slower" }, down = { "air_faster" } })
                end
            elseif part == "profile" then
                word(tr("k_save"), "", tr("profile"), 1, function() send("save") end)
                word(tr("k_load"), "", tr("profile"), 1, function() send("load") end)
                word(tr("k_reset"), "", tr("pad_reset"), 2, function() send("reset") end)
                local asking = clock < app.confirm_erase
                word(tr(if asking then "k_sure" else "k_erase"), if asking then tr("k_erase") else "", tr("pad_reset"), 2, function()
                    if clock < app.confirm_erase then
                        app.confirm_erase = 0
                        send("erase")
                    else
                        app.confirm_erase = clock + 4
                    end
                end, true)
            end
            for i = 1, 4 do
                if i == 3 then
                    table.insert(rows, { kind = "badge" })
                end
                if list[i] then
                    table.insert(rows, list[i])
                end
            end
        elseif page == "chassis" then
            for _, n in { "front_height", "rear_height", "front_camber", "rear_camber", "front_width", "rear_width" } do
                table.insert(rows, value_row(n))
            end
        elseif page == "wheels" then
            for _, n in { "front_diameter", "rear_diameter", "front_wheel_width", "rear_wheel_width" } do
                table.insert(rows, value_row(n))
            end
        elseif page == "auto" then
            local on = air ~= nil and air.automatic
            table.insert(rows, { kind = "buttons", items = { { label = tr(if on then "auto_on" else "auto_off"), on = on,
                act = function() send("air_auto") end } } })
            table.insert(rows, { kind = "buttons", items = { { label = tr("moving", slot_text(if air then air.moving else 0)),
                act = function() send("air_moving") end } } })
            table.insert(rows, { kind = "buttons", items = { { label = tr("stopped", slot_text(if air then air.stopped else 0)),
                act = function() send("air_stopped") end } } })
            table.insert(rows, { kind = "buttons", items = { { label = tr("parked", slot_text(if air then air.parked else 0)),
                act = function() send("air_parked") end } } })
            local order = if air then air.order else 0
            table.insert(rows, { kind = "buttons", items = {
                { label = tr("order_all"), on = order == 0, act = function() send("air_order_all") end },
                { label = tr("order_front"), on = order == 1, act = function() send("air_order_front") end },
                { label = tr("order_rear"), on = order == 2, act = function() send("air_order_rear") end },
            } })
            local ms = if air then air.duration else 2000
            table.insert(rows, { kind = "value", label = tr("duration"), value = string.format("%.2f s", ms / 1000),
                n = ms, spec = { "duration", "ms", 250, 10000, 250 }, down = { "air_faster" }, up = { "air_slower" },
                time = true })
        elseif page == "profile" then
            table.insert(rows, { kind = "buttons", items = { { label = tr("save"), act = function() send("save") end } } })
            table.insert(rows, { kind = "buttons", items = { { label = tr("load"), act = function() send("load") end } } })
            table.insert(rows, { kind = "buttons", items = { { label = tr("reset_all"), act = function() send("reset") end } } })
            local asking = clock < app.confirm_erase
            table.insert(rows, { kind = "buttons", items = { { label = tr(if asking then "erase_ask" else "erase"), danger = true,
                act = function()
                    if clock < app.confirm_erase then
                        app.confirm_erase = 0
                        send("erase")
                    else
                        app.confirm_erase = clock + 4
                    end
                end } } })
        end
        return rows
    end
    self.build = build

    local function sel_of(page: string): { number }
        local s = app.sel[page]
        if s == nil then
            s = { 1, 1 }
            app.sel[page] = s
        end
        return s
    end

    local function title_of(page: string): string
        if page == "home" then
            return tr("app")
        end
        return tr(page)
    end

    -- ---------------------------------------------------------- input

    local said_family: { [number]: boolean } = {}
    local function control_down(list: { number }): boolean
        for i, h in list do
            local ok, v = call("PAD::IS_CONTROL_PRESSED", "i32,u32->b", 0, h)
            if ok and v == true then
                if not said_family[i] then
                    said_family[i] = true
                    log("the game's " .. FAMILY[i] .. " buttons reach the app")
                end
                return true
            end
        end
        return false
    end
    local function key_down(vk: number): boolean
        local ok, v = pcall(vise.input.is_key_down, vk)
        return ok and v == true
    end
    local function pad_down(name: string): boolean
        local ok, v = pcall(vise.input.pad_is_down, name)
        return ok and v == true
    end
    local function axis(name: string): number
        local ok, v = pcall(vise.input.pad_axis, name)
        return if ok and type(v) == "number" then v else 0
    end

    -- Up, down, left, right, A, B: held now from any source, the game's own menu buttons too (a DualSense
    -- the runner reads itself reaches only the game); they are read before the app switches them off for the
    -- phone. 0.4.1: always, not only while VISE has no pad: VISE can report a pad and still not see the one in
    -- the hand. One held state for all sources, so a button seen by both is one press.
    local function signals(): { boolean }
        local y, x = axis("LEFT_Y"), axis("LEFT_X")
        local s = {}
        for i = 1, 6 do
            local d = pad_down(PADS[i])
            for _, k in KEYS[i] do
                d = d or key_down(k)
            end
            d = d or control_down(MENU[i])
            s[i] = d
        end
        s[UP] = s[UP] or y > 0.5
        s[DOWN] = s[DOWN] or y < -0.5
        s[LEFT] = s[LEFT] or x < -0.5
        s[RIGHT] = s[RIGHT] or x > 0.5
        return s
    end

    local held = { false, false, false, false, false, false }
    local rep = { 0.0, 0.0, 0.0, 0.0 }
    local hold: any = nil -- { item, since, done } while A is held on a preset
    local key_rep: any = nil -- 0.2.0: { row page, row index, next } while A is held on a key
    local key_flash: any = nil -- 0.3.1: a word key looks pressed for a moment

    local function block_controls()
        for _, h in BLOCK do
            call("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, h, false)
        end
    end

    -- ---------------------------------------------------------- the phone in the hand

    local phone = { ent = nil :: string?, rt = -1, on = nil :: string?, was = -1, fails = 0, warm = 0 }

    local function valid(h: any): boolean
        return type(h) == "string" and vise.native.handle_valid(h)
    end
    local function player_ped(): string?
        local ok, h = call("PLAYER::PLAYER_PED_ID", "->h")
        return if ok and valid(h) then h else nil
    end
    local function exists(h: string): boolean
        local ok, r = call("ENTITY::DOES_ENTITY_EXIST", "h->b", h)
        return ok and r == true
    end
    local function phone_api(): any
        local g = vise.gameui
        if type(g) ~= "table" or type(g.phone) ~= "table" then
            return nil
        end
        local ok, avail = pcall(g.available)
        return if ok and avail == true then g.phone else nil
    end
    local function phone_is_open(): boolean
        local ph = phone_api()
        if ph == nil then
            return false
        end
        local ok, open = pcall(ph.is_open)
        return ok and open == true
    end

    local function phone_entity(): string?
        local ped = player_ped()
        if ped == nil then
            return nil
        end
        local okm, model = call("MOBILE::_GET_MOBILE_PHONE_MODEL_FOR_PED", "h->u32", ped)
        for _, name in { "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND", "ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND" } do
            local ok, e = call(name, "h->h", ped)
            if ok and valid(e) then
                local ok2, m = call("ENTITY::GET_ENTITY_MODEL", "h->u32", e)
                if ok2 and okm and type(m) == "number" and m ~= 0 and m == model then
                    return e
                end
            end
        end
        return nil
    end

    local function phone_attach(): boolean
        if phone.rt >= 0 and phone.on ~= nil and valid(phone.on) and exists(phone.on) then
            return true
        end
        if phone.fails >= 3 then
            return false
        end
        local e = phone_entity()
        if e == nil then
            log_once("nophone", "the phone in the hand was not found: the app is drawn over it instead")
            return false
        end
        if phone.rt < 0 then
            local ok, id = call("GRAPHICS::_ALLOCATE_RENDER_TARGET", "i32,i32,i32,b->i32", RT_W, RT_H, 28, false)
            if not ok or type(id) ~= "number" or id < 0 then
                phone.fails += 1
                log("no render target for the phone's display (" .. tostring(id) .. "): drawn over it instead")
                return false
            end
            phone.rt = id
        end
        if phone.on ~= e and phone.warm < 3 then
            phone.ent = e -- a few frames into it first, so the phone never shows an empty display
            return true
        end
        if phone.on ~= e then
            local ok, was = call("HUD::_GET_ENTITY_RENDER_TARGET_ID", "h,i32->i32", e, 0)
            phone.was = if ok and type(was) == "number" and was ~= phone.rt then was else -1
            call("GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY", "h,i32,i32->i32", e, 0, phone.rt)
            phone.on = e
            log_once("rt", "the app is on the phone's display (render target " .. phone.rt .. ")")
        end
        phone.ent = e
        return true
    end

    local function phone_detach()
        if phone.on and phone.was > 0 and valid(phone.on) then
            call("GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY", "h,i32,i32->i32", phone.on, 0, phone.was)
        end
        if phone.rt >= 0 then
            call("GRAPHICS::_DEALLOCATE_RENDER_TARGET", "i32->", phone.rt)
        end
        phone.rt, phone.on, phone.was, phone.warm = -1, nil, -1, 0
    end

    local function to_screen(x: number, y: number, z: number, sw: number, sh: number): (number?, number?)
        local bx, by = buffer.create(8), buffer.create(8)
        local ok, on = call("GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD", "v3,buf,buf->b", x, y, z, bx, by)
        if not ok or on ~= true then
            return nil, nil
        end
        local fx, fy = buffer.readf32(bx, 0), buffer.readf32(by, 0)
        if not (fx > -0.5 and fx < 1.5 and fy > -0.5 and fy < 1.5) then
            return nil, nil
        end
        return fx * sw, fy * sh
    end

    -- The phone's display on the screen now as a box (x, y, w, h in pixels), or nil.
    local function phone_box(sw: number, sh: number): (number?, number?, number?, number?)
        local e = phone.ent
        if e == nil or not valid(e) then
            e = phone_entity()
            phone.ent = e
        end
        if e == nil then
            return nil
        end
        local x1, y1, x2, y2 = math.huge, math.huge, -math.huge, -math.huge
        for i = 0, 3 do
            local ox = if i == 0 or i == 3 then FACE[1] else FACE[2]
            local oz = if i < 2 then FACE[4] else FACE[3]
            local ok, x, y, z = call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "h,v3->v3", e, ox, FACE[5], oz)
            if not ok or type(x) ~= "number" then
                return nil
            end
            local px, py = to_screen(x, y, z, sw, sh)
            if px == nil then
                return nil
            end
            x1, y1, x2, y2 = math.min(x1, px), math.min(y1, py :: number), math.max(x2, px), math.max(y2, py :: number)
        end
        if x2 - x1 < sw * 0.03 or y2 - y1 < sh * 0.08 then
            return nil
        end
        return x1, y1, x2 - x1, y2 - y1
    end

    local function screen_size(): (number, number)
        local bw, bh = buffer.create(8), buffer.create(8)
        if call("GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION", "buf,buf->", bw, bh) then
            local w, h = buffer.readi32(bw, 0), buffer.readi32(bh, 0)
            if w >= 320 and h >= 200 and w <= 16384 and h <= 16384 then
                return w, h
            end
        end
        return 1920, 1080
    end

    -- ---------------------------------------------------------- open, close, act

    local function close_app()
        if app.mode == "phone" then
            phone_detach()
        end
        app.open = false
        app.release = true
        hold = nil
        key_rep = nil
    end

    local function open_app()
        local b = (Draw :: any).state.backend
        app.mode = if phone_attach() then "phone" else "screen"
        app.open = true
        app.page = "home"
        app.splash_until = clock + 1.0
        app.confirm_erase = 0
        held = signals() -- what is held now (the button that chose the icon) is no press
        hold = nil
        key_rep = nil
        read_state()
        self.last_feedback = if state then state.feedback else nil
        log("the app opens (" .. app.mode .. ", drawing " .. tostring(b) .. ")")
        -- 0.4.1: which controller VISE reads, once per opening: a report of buttons that do nothing then says
        -- whether VISE sees the pad in the hand at all (a DualSense the runner reads itself, it does not)
        do
            local inp: any = vise.input
            local function ask(f: string): string
                local ok, v = pcall(function() return inp[f]() end)
                return if ok and v ~= nil then tostring(v) else "?"
            end
            log("controller: VISE " .. (if ask("pad_connected") == "true" then "reads a pad: " .. ask("pad_type") .. " '"
                .. ask("pad_name") .. "' through " .. ask("pad_backend") else "reads no pad (only keys)"))
        end
    end
    self.open_app = open_app

    local function go(page: string)
        app.page = page
        local s = sel_of(page)
        s[1], s[2] = 1, 1
    end

    local function adjust(row: any, dir: number)
        local list = if dir < 0 then row.down else row.up
        for _, c in list do
            send(c)
        end
    end

    -- One tick of the open app's buttons.
    local function app_input()
        local s = signals()
        local press = {}
        for i = 1, 6 do
            press[i] = s[i] and not held[i]
        end
        -- up, down, left, right repeat while held
        local fire = {}
        for i = 1, 4 do
            if press[i] then
                fire[i] = true
                rep[i] = clock + 0.4
            elseif s[i] and held[i] and clock >= rep[i] then
                fire[i] = true
                rep[i] = clock + (if i >= LEFT then 0.09 else 0.15)
            end
        end
        held = s

        if clock < app.splash_until then
            if press[BACK] then
                close_app()
            end
            return
        end

        local rows = build(app.page)
        local sel = sel_of(app.page)
        sel[1] = math.clamp(sel[1], 1, #rows)
        local row = rows[sel[1]]
        local items = row.items
        if items then
            sel[2] = math.clamp(sel[2], 1, #items)
        end

        -- 0.2.0: A held on a key: once at once, again after 0.4 s every 0.12 s
        if key_rep then
            if not s[ACCEPT] or app.page ~= key_rep.page or sel[1] ~= key_rep.row or row.kind ~= "key" then
                key_rep = nil
            else
                if clock >= key_rep.next then
                    key_rep.next = clock + 0.12
                    for _, c in row.press do
                        send(c)
                    end
                end
                return
            end
        end
        -- A held on a preset: saved once at HOLD_SAVE, else applied when let go
        if hold then
            if not s[ACCEPT] then
                if not hold.done then
                    hold.item.act()
                end
                hold = nil
            elseif not hold.done and clock - hold.since >= HOLD_SAVE then
                hold.done = true
                hold.item.hold()
            end
            return
        end

        if fire[UP] then
            sel[1] = (sel[1] - 2) % #rows + 1
        elseif fire[DOWN] then
            sel[1] = sel[1] % #rows + 1
        elseif fire[LEFT] or fire[RIGHT] then
            local dir = if fire[LEFT] then -1 else 1
            if row.kind == "badge" then
                app.part = (app.part - 1 + dir) % #parts() + 1
                return
            end
            if row.kind == "value" or (row.kind == "key" and row.up) then
                adjust(row, dir)
            elseif items then
                sel[2] = math.clamp(sel[2] + dir, 1, #items)
            end
        elseif press[ACCEPT] then
            if row.kind == "key" then
                if row.act then
                    row.act()
                else
                    for _, c in row.press do
                        send(c)
                    end
                end
                if row.rep then
                    key_rep = { page = app.page, row = sel[1], next = clock + 0.4 }
                end
                key_flash = { row = sel[1], until_t = clock + 0.15 }
            elseif row.kind == "badge" then
                app.part = app.part % #parts() + 1
                app.confirm_erase = 0
            elseif row.kind == "value" then
                if row.reset then
                    for _, c in row.reset do
                        send(c)
                    end
                end
            elseif items then
                local it = items[sel[2]]
                if it.go then
                    go(it.go)
                elseif it.hold then
                    hold = { item = it, since = clock, done = false }
                elseif it.act then
                    it.act()
                end
            end
        elseif press[BACK] then
            if app.page == "home" then
                close_app()
            else
                -- 0.2.0: the inner pages go back to the menu, the menu to the controller; on the
                -- tile or the badge it came from
                local from = app.page
                local to = "home"
                app.page = to
                local hs = sel_of(to)
                for r, hr in build(to) do
                    if hr.go == from then
                        hs[1], hs[2] = r, 1
                    end
                    for c, it in hr.items or {} do
                        if it.go == from then
                            hs[1], hs[2] = r, c
                        end
                    end
                end
            end
        end
    end

    -- ---------------------------------------------------------- the car you sit in (0.2.0)

    -- Its side as the game has it: once per car, rays from above and from below at 36 places along
    -- its length (each at three or two places across) give the body's top and bottom edge, in the
    -- car's own frame. The wheels are read live from their bones, so lowering, lifting and bigger
    -- wheels show on the screen as they are on the street.
    local SCAN_N = 36
    local SCAN_PER_TICK = 6
    local BONES = {
        front = { joaat("wheel_lf"), joaat("wheel_rf") },
        rear = { joaat("wheel_lr"), joaat("wheel_rr") },
    }
    local car: any = nil

    local function v3_ok(ok: boolean, x: any, y: any, z: any): (number?, number?, number?)
        if ok and type(x) == "number" and type(y) == "number" and type(z) == "number" and x == x and y == y and z == z then
            return x, y, z
        end
        return nil, nil, nil
    end
    local function to_world(h: string, x: number, y: number, z: number): (number?, number?, number?)
        return v3_ok(call("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", "h,v3->v3", h, x, y, z))
    end
    local function to_local(h: string, x: number, y: number, z: number): (number?, number?, number?)
        return v3_ok(call("ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS", "h,v3->v3", h, x, y, z))
    end

    -- A ray between two points of the car's frame: the height (car frame) where it meets the car, or nil.
    local function ray(h: string, ped: string, x: number, y: number, z1: number, z2: number): number?
        local ax, ay, az = to_world(h, x, y, z1)
        local bx, by, bz = to_world(h, x, y, z2)
        if ax == nil or bx == nil then
            return nil
        end
        local ok, id = call("SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", "v3,v3,i32,h,i32->i32",
            ax, ay, az, bx, by, bz, -1, ped, 4)
        if not ok or type(id) ~= "number" or id == 0 then
            return nil
        end
        local hit, pos, nrm, ent = buffer.create(4), buffer.create(16), buffer.create(16), buffer.create(16)
        local ok2, status = call("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->i32", id, hit, pos, nrm, ent,
            false)
        if not ok2 or status ~= 2 or buffer.readi32(hit, 0) == 0 or buffer.readstring(ent, 0, 16) ~= h then
            return nil
        end
        local _, _, lz = to_local(h, buffer.readf32(pos, 0), buffer.readf32(pos, 4), buffer.readf32(pos, 8))
        return lz
    end

    local function vehicle_now(): (string?, string?)
        local ped = player_ped()
        if ped == nil then
            return nil, nil
        end
        local ok, veh = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
        if ok and valid(veh) then
            return veh, ped
        end
        -- 0.3.17: on foot, the car you left while VI-Stance keeps it selected (VI-Stance with on-foot
        -- selection: within 30 m); the original VI-Stance ends the selection on exit, and then there is none
        if state and state.selected then
            local okl, last = call("PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h")
            if okl and valid(last) then
                return last, ped
            end
        end
        return nil, ped
    end

    -- The game's name of a model ("" when it has none for us).
    local function model_name(model: any): string
        local ok, label = call("VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u64->u32", model)
        if not ok or type(label) ~= "number" or label == 0 then
            return ""
        end
        local out = buffer.create(256)
        local ok2, n = call("VISE::_GET_TEXT_LABEL", "u32,buf,i32->i32", label, out, 256)
        if not ok2 or type(n) ~= "number" or n <= 0 then
            return ""
        end
        return buffer.readstring(out, 0, math.min(n, 64))
    end

    local function car_new(h: string): any
        -- 0.3.1: GTA VI's model hashes are 64 bits ("0x" and 16 digits); the low 32 bits name nothing
        local okm, raw = call("ENTITY::GET_ENTITY_MODEL", "h->u64", h)
        local digits = if okm and type(raw) == "string" then string.match(raw, "^0[xX](%x+)$") else nil
        local model: any = if digits and #digits <= 16 then "0x" .. string.rep("0", 16 - #digits) .. string.upper(digits) else raw
        okm = okm and digits ~= nil
        local bmin, bmax = buffer.create(16), buffer.create(16)
        local ok = okm and call("MISC::GET_MODEL_DIMENSIONS", "u64,buf,buf->", model, bmin, bmax)
        local c: any = { h = h, model = model, top = {}, bot = {}, i = 0, done = false, live_next = 0.0, wheels = {} }
        if ok then
            c.xmin, c.ymin, c.zmin = buffer.readf32(bmin, 0), buffer.readf32(bmin, 4), buffer.readf32(bmin, 8)
            c.xmax, c.ymax, c.zmax = buffer.readf32(bmax, 0), buffer.readf32(bmax, 4), buffer.readf32(bmax, 8)
        end
        if not ok or not (c.ymax - c.ymin > 0.5 and c.ymax - c.ymin < 30 and c.zmax - c.zmin > 0.3) then
            c.xmin, c.ymin, c.zmin, c.xmax, c.ymax, c.zmax = -0.95, -2.3, -0.6, 0.95, 2.3, 0.75
            log_once("dims" .. tostring(model), "the car's size is not known to the game: drawn at a common size")
        end
        c.name = model_name(model)
        -- 0.3.0: its picture, when the game's model is one of ours
        if CARS and type(model) == "string" then
            local e = CARS.cars[model]
            if e then
                c.pic = { atlas = e[1], col = e[2], row = e[3], cy = e[4], cz = e[5], ppm = e[6] }
            end
        end
        if CARS == nil then
            log_once("nocars", "lib/vise_stance_cars.luau is not there: every car is drawn from the scan")
        elseif c.pic == nil then
            log_once("nopic" .. tostring(model), "no picture of model " .. tostring(model) .. ": drawn from the scan")
        end
        -- the wheel bones, left side first
        for axle, names in BONES do
            for _, b in names do
                local okb, i = call("ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME", "h,u32->i32", h, b)
                if okb and type(i) == "number" and i >= 0 then
                    c.wheels[axle] = { bone = i }
                    break
                end
            end
        end
        log(string.format("the car: %s (model %s, %.2f m long), wheel bones %s/%s", if c.name ~= "" then c.name else "no name",
            tostring(model), c.ymax - c.ymin, if c.wheels.front then "front" else "-", if c.wheels.rear then "rear" else "-"))
        return c
    end

    -- Where each axle's wheel is now (car frame) and its radius.
    local function car_wheels(c: any)
        local len = c.ymax - c.ymin
        for axle, sign in { front = 1, rear = -1 } do
            local w = c.wheels[axle] or {}
            c.wheels[axle] = w
            local diam = if state then state[axle .. "_diameter"] else 100
            local y, z, r = nil, nil, nil
            if w.bone then
                local wx, wy, wz = v3_ok(call("ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", c.h, w.bone))
                if wx then
                    local _, ly, lz = to_local(c.h, wx :: number, wy :: number, wz :: number)
                    y, z = ly, lz
                    local bz = buffer.create(4)
                    local okg, found = call("MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", "v3,buf,buf->b", wx, wy,
                        (wz :: number) + 0.4, bz, buffer.create(16))
                    local gz = if okg and found == true then buffer.readf32(bz, 0) else nil
                    if gz and gz == gz then
                        local d = (wz :: number) - gz
                        if d > 0.12 and d < 1.2 then
                            r = d
                        end
                    end
                end
            end
            if y == nil then
                log_once("nobone" .. axle, "the " .. axle .. " wheel's bone is not there: it is drawn where wheels usually are")
                y = if sign > 0 then c.ymax - len * 0.18 else c.ymin + len * 0.18
            end
            r = r or w.r or 0.33 * (diam or 100) / 100
            z = z or (c.zmin + (r :: number))
            w.y, w.z, w.r = y, z, r
        end
    end

    local function car_scan(c: any, ped: string)
        local len = c.ymax - c.ymin
        local hw = math.max(c.xmax, -c.xmin)
        for _ = 1, SCAN_PER_TICK do
            if c.i >= SCAN_N then
                break
            end
            local i = c.i
            c.i += 1
            local y = c.ymin + (i + 0.5) / SCAN_N * len
            local top, bot = nil, nil
            for _, x in { 0, -0.3 * hw, 0.3 * hw } do
                local z = ray(c.h, ped, x, y, c.zmax + 0.4, c.zmin - 0.1)
                if z and (top == nil or z > top) then
                    top = z
                end
            end
            for _, x in { -0.7 * hw, 0.7 * hw } do
                local z = ray(c.h, ped, x, y, c.zmin + 0.04, c.zmax + 0.1)
                if z and (bot == nil or z < bot) then
                    bot = z
                end
            end
            c.top[i + 1], c.bot[i + 1] = top, bot
        end
        if c.i < SCAN_N then
            return
        end
        -- the slices the rays found; the bounding box often reaches past the bumpers
        local first, last, found = nil, nil, 0
        for i = 1, SCAN_N do
            if c.top[i] then
                first = first or i
                last = i
                found += 1
            end
        end
        if found < SCAN_N / 3 then
            log("the rays found the car's side in " .. found .. " of " .. SCAN_N .. " places: it is drawn as its box")
            first, last = 1, SCAN_N
            for i = 1, SCAN_N do
                local t = (i - 0.5) / SCAN_N
                local nose = math.min(t, 1 - t)
                c.top[i] = c.zmax - (if nose < 0.12 then (0.12 - nose) * 3 else 0)
                c.bot[i] = c.zmin + (c.zmax - c.zmin) * 0.12
            end
        else
            log("the car's side: " .. found .. " of " .. SCAN_N .. " places found")
        end
        -- gaps filled from their neighbours; a bottom not found sits a little over the ground
        local function fill(list: { number? }, default: number)
            for i = first :: number, last :: number do
                if list[i] == nil then
                    local a, b = nil, nil
                    for j = i - 1, first :: number, -1 do
                        if list[j] then
                            a = j
                            break
                        end
                    end
                    for j = i + 1, last :: number do
                        if list[j] then
                            b = j
                            break
                        end
                    end
                    if a and b then
                        list[i] = (list[a] :: number) + ((list[b] :: number) - (list[a] :: number)) * (i - a) / (b - a)
                    else
                        list[i] = if a then list[a] elseif b then list[b] else default
                    end
                end
            end
        end
        fill(c.top, c.zmax)
        fill(c.bot, c.zmin + (c.zmax - c.zmin) * 0.12)
        c.first, c.last = first, last
        car_wheels(c)
        -- the arches stay where the wheels were at the scan (they belong to the body)
        c.arch = {}
        for axle, w in c.wheels do
            c.arch[axle] = { y = w.y, z = w.z, r = w.r * 1.12 }
        end
        c.done = true
    end

    -- Each tick while the app is open: the car you sit in, scanned once, its wheels live.
    -- 0.3.6: which rim is fitted. _IS_MOD_INSTALLED_ON_VEHICLE said yes to 532 of 586 rims of a stock
    -- Elegy (it seems to tell whether a rim fits); so the wheel slot itself is asked, once per car.
    local function rim_step(c: any)
        if RIMS == nil or c.rim_done then
            return
        end
        c.rim_done = true
        local ok, item = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", c.h, RIMS.slot)
        if not ok or type(item) ~= "number" then
            log("rims: the game would not say which rim is fitted: " .. tostring(item))
            return
        end
        local name = "(not a rim known)"
        for _, it in RIMS.items do
            if it[1] == item then
                name = if it[2] ~= "" then it[2] else "(a rim without a model)"
                break
            end
        end
        c.rim_item = item
        c.rim_name = if string.sub(name, 1, 4) == "rim_" then name else nil
        log(string.format("rim of model %s: 0x%08X %s", tostring(c.model), item, name))
    end

    local last_report = ""
    local function car_step()
        local veh, ped = vehicle_now()
        -- 0.3.13, a test only: what VI-Stance reports in a car and on foot, written when it changes
        if state then
            local said_now = string.format("in a car: %s; VI-Stance: online %s, selected %s, loaded %s, plate '%s', generation %s",
                tostring(veh ~= nil), tostring(state.online), tostring(state.selected), tostring(state.loaded), state.plate,
                state.generation)
            if said_now ~= last_report then
                last_report = said_now
                log(said_now)
            end
        end
        if veh == nil then
            car = nil
            return
        end
        if car == nil or car.h ~= veh then
            car = car_new(veh)
        end
        if not car.done and car.pic then
            car_wheels(car) -- its picture needs no scan
            car.done = true
            log(string.format("the car's picture: atlas %d, place %d/%d", car.pic.atlas, car.pic.col, car.pic.row))
        elseif not car.done then
            car_scan(car, ped :: string)
        elseif clock >= car.live_next then
            car.live_next = clock + 0.1
            car_wheels(car)
        end
        if car.done then
            rim_step(car)
        end
    end
    self.car = function()
        return car
    end

    -- ---------------------------------------------------------- drawing

    local function T(s: string, x: number, y: number, o: any): (number, number)
        if test.text then
            test.text(s)
        end
        return Draw.text(App.plain(s), x, y, o)
    end

    local function status_line(): (string, any)
        if state == nil or stale >= 1.5 or not state.online then
            return tr("offline"), C.red
        elseif not state.selected then
            return tr("no_car"), C.muted
        elseif state.air.transition then
            return tr("moving_pct", math.floor(state.air.progress / 10)), C.accent
        elseif not state.applied then
            return tr("waiting"), C.muted
        end
        if state.air.automatic then -- 0.2.1: the automatic's state with it (its part has no room)
            local word = tr(({ [0] = "st_wait", [1] = "st_stopped", [2] = "st_moving", [3] = "st_parked" })[state.air.motion] or "st_wait")
            return tr("ready") .. " · " .. word, C.green
        end
        return tr("ready"), C.green
    end

    local function draw_splash(X: number, Y: number, W: number, H: number, s: number)
        Draw.rect(X, Y, W, H, C.bg)
        local cx = X + W / 2
        -- three bars rising like a suspension gauge
        for i = 0, 2 do
            local h = (60 + i * 40) * s
            Draw.round_rect(cx - 70 * s + i * 50 * s, Y + H * 0.40 - h, 36 * s, h, 8 * s, if i == 2 then C.accent else C.accent_dim)
        end
        T("STANCE", cx, Y + H * 0.44, { size = 86 * s, face = "bold", color = C.white, align = "center" })
        T(tr("tagline"), cx, Y + H * 0.44 + 100 * s, { size = 26 * s, face = "bold", color = C.accent, align = "center",
            tracking = 6 * s })
        T("VI-Stance", cx, Y + H - 90 * s, { size = 20 * s, color = C.muted, align = "center" })
    end

    -- 0.2.1: a rounded box; chosen, a ring in the accent round it that follows its corners (the
    -- kit's frame is square)
    local function box(x: number, y: number, w: number, h: number, r: number, fill: any, ring: any, s: number)
        if ring then
            local t = 3 * s
            Draw.round_rect(x, y, w, h, r, ring)
            Draw.round_rect(x + t, y + t, w - 2 * t, h - 2 * t, math.max(r - t, 1), fill)
        else
            Draw.round_rect(x, y, w, h, r, fill)
        end
    end

    local function draw_value_row(row: any, x: number, y: number, w: number, h: number, s: number, chosen: boolean)
        box(x, y, w, h, 14 * s, C.row, if chosen then C.accent else nil, s)
        local mid = y + h / 2
        T(row.label, x + 22 * s, mid - 14 * s, { size = 26 * s, face = "bold", color = C.white, max_width = w * 0.48 })
        -- the value between two arrows on the right
        local ax = x + w - 34 * s
        local col = if chosen then C.accent else C.muted
        Draw.shape("chevron_right", ax - 6 * s, mid - 14 * s, 28 * s, 28 * s, col)
        if row.both then
            Draw.shape("tri_down", ax - 128 * s, mid - 13 * s, 26 * s, 26 * s, C.white, 180)
            Draw.shape("tri_down", ax - 92 * s, mid - 13 * s, 26 * s, 26 * s, C.white)
            Draw.shape("chevron_left", ax - 176 * s, mid - 14 * s, 28 * s, 28 * s, col)
        else
            local tw = T(row.value, ax - 18 * s, mid - 14 * s, { size = 26 * s, face = "bold", color = C.white, align = "right" })
            Draw.shape("chevron_left", ax - 18 * s - (tw or 0) - 40 * s, mid - 14 * s, 28 * s, 28 * s, col)
        end
        -- a thin bar of where the value sits in its range, its zero marked
        local spec = row.spec
        if row.n and spec and not row.both then
            local bx, bw, by = x + 22 * s, w - 44 * s, y + h - 12 * s
            local lo, hi, zero = spec[3], spec[4], spec[5]
            local function at(v: number): number
                return bx + bw * math.clamp((v - lo) / (hi - lo), 0, 1)
            end
            Draw.rect(bx, by, bw, 3 * s, C.line)
            local a, b = at(zero), at(row.n)
            Draw.rect(math.min(a, b), by, math.max(2 * s, math.abs(b - a)), 3 * s, C.accent)
        end
    end

    local function draw_presets(row: any, x: number, y: number, w: number, h: number, s: number, chosen: boolean, sel: number)
        local gap = 16 * s
        local bw = (w - gap * 2) / 3
        for i, it in row.items do
            local bx = x + (i - 1) * (bw + gap)
            local on = chosen and sel == i
            box(bx, y, bw, h, 18 * s, if it.active then C.accent_dim else C.row, if on then C.accent else nil, s)
            T(it.label, bx + bw / 2, y + 12 * s, { size = 46 * s, face = "bold", color = if it.saved then C.white else C.muted,
                align = "center" })
            local p = if state then state.air.presets[i] else nil
            local sub = if p and p.saved then signed(p.front, "") .. " / " .. signed(p.rear, "") else tr("empty")
            T(sub, bx + bw / 2, y + h - 34 * s, { size = 20 * s, color = C.muted, align = "center", max_width = bw - 12 * s })
            -- holding A fills the button from below
            if hold and hold.item.preset == i then
                local f = math.clamp((clock - hold.since) / HOLD_SAVE, 0, 1)
                Draw.rect(bx + 10 * s, y + h - 8 * s, (bw - 20 * s) * f, 5 * s, if hold.done then C.green else C.accent)
            end
        end
    end

    local function draw_buttons(row: any, x: number, y: number, w: number, h: number, s: number, chosen: boolean, sel: number,
        tile: boolean)
        local n = #row.items
        local gap = 12 * s
        local bw = (w - gap * (n - 1)) / n
        for i, it in row.items do
            local bx = x + (i - 1) * (bw + gap)
            local on = chosen and sel == i
            box(bx, y, bw, h, 14 * s, if it.on then C.accent_dim else C.row,
                if on then (if it.danger then C.red else C.accent) else nil, s)
            local size = if n >= 3 then 20 * s else 26 * s
            local col = if it.danger then C.red else C.white
            if tile or n >= 2 then
                T(it.label, bx + bw / 2, y + h / 2 - size * 0.55, { size = size, face = "bold", color = col, align = "center",
                    max_width = bw - 16 * s })
            else
                T(it.label, bx + 22 * s, y + h / 2 - size * 0.55, { size = size, face = "bold", color = col, max_width = bw - 70 * s })
            end
            if it.go then
                Draw.shape("chevron_right", bx + bw - 34 * s, y + h / 2 - 12 * s, 24 * s, 24 * s, C.muted)
            end
        end
    end

    local function hint_for(row: any): string
        if row.kind == "key" and row.text then
            return tr("hint_button")
        elseif row.kind == "key" then
            return tr(if row.time then "hint_time" else "hint_key")
        elseif row.kind == "badge" then
            return tr("hint_badge")
        elseif row.kind == "value" then
            return tr(if row.time then "hint_time" else "hint_value")
        elseif row.kind == "presets" then
            return tr("hold_hint")
        end
        return tr("hint_button")
    end

    -- 0.2.0: the car you sit in, from the side, front to the right, as the game has it (see the car
    -- above): its body from the scan, its wheels where they are now, standing on the ground. Lowered,
    -- the body comes down over the tyres; the arches move with the body.
    -- a wheel at x, y of radius r on the screen: the tyre, then the car's own rim when its picture is
    -- there (0.3.7), else a drawn one
    local function draw_wheel(c: any, x: number, y: number, r: number)
        Draw.shape("circle", x - r, y - r, r * 2, r * 2, C.tire)
        local e = if RIMPICS and c.rim_name then RIMPICS.rims[c.rim_name] else nil
        local pic = if e then Draw.picture("lib/vise_stance_rims_" .. e[1] .. ".png", "vise_stance_rims_" .. e[1]) else nil
        if e and pic == nil then
            log_once("rimfail" .. e[1], "lib/vise_stance_rims_" .. e[1] .. ".png could not be loaded: the rim is drawn")
        end
        if pic then
            local ri = r * 0.72
            local u, cs = RIMPICS.cell / RIMPICS.size, RIMPICS.cell
            Draw.image(pic, x - ri, y - ri, ri * 2, ri * 2, nil,
                { e[2] * u, e[3] * u, (e[2] * cs + cs) / RIMPICS.size, (e[3] * cs + cs) / RIMPICS.size })
            return
        end
        local ri = r * 0.66
        Draw.shape("circle", x - ri, y - ri, ri * 2, ri * 2, C.rim)
        local inner = r * 0.5
        Draw.shape("circle", x - inner, y - inner, inner * 2, inner * 2, C.spokes)
        local hub = r * 0.15
        Draw.shape("circle", x - hub, y - hub, hub * 2, hub * 2, C.rim)
    end

    local function draw_car(X: number, Y: number, W: number, H: number, s: number)
        local gy = Y + H - 44 * s -- the ground on the screen
        local c = car
        local pic = if c ~= nil and c.done and c.pic and CARS then
            Draw.picture("lib/vise_stance_cars_" .. c.pic.atlas .. ".png", "vise_stance_cars_" .. c.pic.atlas) else nil
        if c ~= nil and c.done and c.pic and pic == nil then
            log_once("picfail" .. c.pic.atlas, "lib/vise_stance_cars_" .. c.pic.atlas .. ".png could not be loaded: the car is scanned")
            c.pic, c.done = nil, false
        end
        if pic then
            -- 0.3.0: its picture, rendered from the game's model; its wheels where they are now
            local e, wf, wr = c.pic, c.wheels.front, c.wheels.rear
            local zg = ((wf.z - wf.r) + (wr.z - wr.r)) / 2 -- the ground under the car, its own frame
            local k = math.min((W - 70 * s) / (c.ymax - c.ymin), (H - 90 * s) / math.max(c.zmax - zg, 0.8))
            local cx, ym = X + W / 2, (c.ymin + c.ymax) / 2
            local function sx(y: number): number
                return cx + (y - ym) * k
            end
            local function sy(z: number): number
                return gy - (z - zg) * k
            end
            local hw, hh = CARS.cell_w / 2 / e.ppm, CARS.cell_h / 2 / e.ppm
            local S = CARS.size
            Draw.image(pic, sx(e.cy - hw), sy(e.cz + hh), 2 * hw * k, 2 * hh * k, nil,
                { e.col * CARS.cell_w / S, e.row * CARS.cell_h / S, (e.col + 1) * CARS.cell_w / S, (e.row + 1) * CARS.cell_h / S })
            for _, w in { wr, wf } do
                draw_wheel(c, sx(w.y), sy(w.z), w.r * k)
            end
            Draw.rect(X + 10 * s, gy + 1.5 * s, W - 20 * s, 40 * s, C.bg)
            Draw.rect(X + 30 * s, gy, W - 60 * s, 3 * s, C.line)
            if state and state.selected and state.plate ~= "BIKE" then -- 0.4.2: a motorbike has no ride height
                T(tr("r") .. " " .. signed(state.rear_height, ""), sx(wr.y), gy + 10 * s,
                    { size = 22 * s, face = "bold", color = C.white, align = "center" })
                T(tr("f") .. " " .. signed(state.front_height, ""), sx(wf.y), gy + 10 * s,
                    { size = 22 * s, face = "bold", color = C.white, align = "center" })
            end
            return
        end
        if c == nil or not c.done or c.first == nil then
            Draw.rect(X + 30 * s, gy, W - 60 * s, 3 * s, C.line)
            local word = if c ~= nil then tr("scanning") elseif state and state.selected then tr("scanning") else tr("no_car")
            T(word, X + W / 2, Y + H / 2 - 16 * s, { size = 24 * s, color = C.muted, align = "center", max_width = W - 40 * s })
            return
        end
        local len = c.ymax - c.ymin
        local dy = len / SCAN_N
        local y0 = c.ymin + (c.first - 1) * dy
        local y1 = c.ymin + c.last * dy
        local wf, wr = c.wheels.front, c.wheels.rear
        -- the ground under the car in its own frame: through the bottoms of both wheels
        local function ground(y: number): number
            local a, b = wr.z - wr.r, wf.z - wf.r
            local t = if math.abs(wf.y - wr.y) > 0.1 then (y - wr.y) / (wf.y - wr.y) else 0.5
            return a + (b - a) * t
        end
        local top_max = -math.huge
        for i = c.first, c.last do
            top_max = math.max(top_max, c.top[i] - ground(c.ymin + (i - 0.5) * dy))
        end
        local k = math.min((W - 70 * s) / (y1 - y0), (H - 90 * s) / math.max(top_max, 0.8))
        local cx = X + W / 2
        local ym = (y0 + y1) / 2
        local function sx(y: number): number
            return cx + (y - ym) * k
        end
        local function sy(y: number, z: number): number
            return gy - (z - ground(y)) * k
        end
        -- the body
        local sw = dy * k + 1.5 * s
        for i = c.first, c.last do
            local y = c.ymin + (i - 0.5) * dy
            local t, b = sy(y, c.top[i]), sy(y, c.bot[i])
            if b > t then
                Draw.rect(sx(y - dy / 2), t, sw, b - t, C.body)
            end
        end
        -- the wheel wells (the body's), then the wheels (where they are now)
        for _, a in c.arch do
            local r = a.r * k
            Draw.shape("circle", sx(a.y) - r, sy(a.y, a.z) - r, r * 2, r * 2, C.well)
        end
        for _, w in { wr, wf } do
            draw_wheel(c, sx(w.y), sy(w.y, w.z), w.r * k)
        end
        -- the body again over a tyre that has come up into its arch
        for i = c.first, c.last do
            local y = c.ymin + (i - 0.5) * dy
            for _, a in c.arch do
                local d = y - a.y
                if math.abs(d) < a.r then
                    local edge = a.z + math.sqrt(a.r * a.r - d * d) -- the arch's top here
                    local t = sy(y, c.top[i])
                    local b = math.min(sy(y, c.bot[i]), sy(y, edge))
                    if b > t + 0.5 then
                        Draw.rect(sx(y - dy / 2), t, sw, b - t, C.body)
                    end
                end
            end
        end
        -- under the ground: the screen again (the wells reach below it), and the ground line
        Draw.rect(X + 10 * s, gy + 1.5 * s, W - 20 * s, 40 * s, C.bg)
        Draw.rect(X + 30 * s, gy, W - 60 * s, 3 * s, C.line)
        -- each axle's height under its wheel
        if state and state.selected and state.plate ~= "BIKE" then -- 0.4.2: a motorbike has no ride height
            T(tr("r") .. " " .. signed(state.rear_height, ""), sx(wr.y), gy + 10 * s,
                { size = 22 * s, face = "bold", color = C.white, align = "center" })
            T(tr("f") .. " " .. signed(state.front_height, ""), sx(wf.y), gy + 10 * s,
                { size = 22 * s, face = "bold", color = C.white, align = "center" })
        end
    end

    -- 0.2.0: one grey key of the controller, an arrow on it; lighter when chosen, darker while held.
    -- 0.3.1: a word key has its word on it instead (red for one that deletes).
    local function draw_key(x: number, y: number, w: number, h: number, s: number, row: any, chosen: boolean, down: boolean)
        box(x, y, w, h, 20 * s, if down then C.key_down elseif chosen then C.key_hi else C.key, if chosen then C.accent else nil, s)
        Draw.rect(x + 18 * s, y + 6 * s, w - 36 * s, 3 * s, C.key_hi) -- the light on its edge
        if row.text then
            T(row.text, x + w / 2, y + h / 2 - 15 * s, { size = 26 * s, face = "bold", color = if row.danger then C.red else C.case,
                align = "center", max_width = w - 24 * s })
        else
            Draw.shape("tri_down", x + w / 2 - 16 * s, y + h / 2 - 12 * s, 32 * s, 24 * s, C.case, if row.dir > 0 then 180 else 0)
        end
    end

    -- Capitals for a pad's name, where the font has them (it has no capital umlauts).
    local function caps(t: string): string
        return if string.find(t, "[\128-\255]") then t else string.upper(t)
    end

    -- A size that fits a word into a width (bold capitals are about 0.66 of their size wide).
    local function fit(t: string, width: number, size: number, k: number?): number
        local _, n = string.gsub(t, "[^\128-\191]", "") -- its characters (VISE has no utf8 library)
        return math.min(size, width / math.max(n * (k or 0.66), 1))
    end

    -- 0.3.11: a message shown in the screen, as the screen's own: a panel in its bezel with a red mark,
    -- standing still (0.3.12: no blinking).
    local function draw_note(x: number, y: number, w: number, h: number, s: number)
        Draw.round_rect(x, y, w, h, 10 * s, C.bezel)
        Draw.rect(x + 4 * s, y + 4 * s, w - 8 * s, h - 8 * s, C.panel)
        Draw.rect(x + 4 * s, y + 4 * s, 6 * s, h - 8 * s, C.accent)
        T(note_text, x + w / 2 + 3 * s, y + h / 2 - 22 * s * 0.6, { size = 22 * s, face = "bold", color = C.white,
            align = "center", max_width = w - 40 * s })
    end

    -- 0.3.8: a screen's look on the upper screen: dark lines across it (0.3.12: no rolling band, no flicker)
    local function draw_crt(x: number, y: number, w: number, h: number, s: number)
        local lines = Draw.picture("lib/vise_stance_scan.png", "vise_stance_scan")
        if lines then
            Draw.image(lines, x + 6 * s, y + 6 * s, w - 12 * s, h - 12 * s, nil, { 0, 0, 1, 1 })
        else
            log_once("scanfail", "lib/vise_stance_scan.png could not be loaded: the screen has no lines")
        end
    end

    -- a text's characters (VISE has no utf8 library)
    local function chars(t: string): { string }
        local out = {}
        for ch in string.gmatch(t, "[%z\1-\127\194-\244][\128-\191]*") do
            table.insert(out, ch)
        end
        return out
    end

    -- 0.3.8: a value in a little LCD window centred on cx, mid; a text too long for it runs through,
    -- a character at a time, with a stop at each end, as an older device would.
    local function lcd(t: string, cx: number, mid: number, w: number, s: number, on: boolean)
        -- 0.3.9: as the upper screen: its bezel, its dark glass and its lines
        local h = 36 * s
        local x, y = cx - w / 2, mid - h / 2
        Draw.rect(x, y, w, h, C.bezel)
        Draw.rect(x + 4 * s, y + 4 * s, w - 8 * s, h - 8 * s, C.bg)
        local lines = Draw.picture("lib/vise_stance_scan.png", "vise_stance_scan")
        if lines then
            Draw.image(lines, x + 4 * s, y + 4 * s, w - 8 * s, h - 8 * s, nil, { 0, 0, 1, 0.1 })
        end
        local size = 18 * s
        local cs = chars(t)
        local fits = math.max(math.floor((w - 16 * s) / (size * 0.66)), 3)
        local shown = t
        if #cs > fits then
            local steps = #cs - fits
            local hold = 6 -- steps standing still at each end (about a second)
            local n = math.floor(clock / 0.16) % (steps + 2 * hold) -- 0.3.12: faster, still a character at a time
            local first = math.clamp(n - hold, 0, steps) + 1
            shown = table.concat(cs, "", first, first + fits - 1)
        end
        T(shown, cx, mid - size * 0.6, { size = size, face = "bold", color = if on then C.white else C.muted,
            align = "center", max_width = w - 12 * s })
    end

    -- 0.2.0: the controller on the phone's display: a black case, the screen with the car, the presets
    -- under it, and below on the rubber the four keys with the badge between them.
    local function draw_controller(X: number, Y: number, W: number, H: number, s: number, rows: { any }, sel: { number })
        Draw.rect(X, Y, W, H, C.case)
        Draw.rect(X, Y, W, 4 * s, C.case_hi)
        -- the screen in its bezel
        local bx, by, bw, bh = X + 22 * s, Y + 30 * s, W - 44 * s, 560 * s
        Draw.round_rect(bx, by, bw, bh, 26 * s, C.bezel)
        local lx, ly, lw, lh = bx + 10 * s, by + 10 * s, bw - 20 * s, bh - 20 * s
        Draw.round_rect(lx, ly, lw, lh, 18 * s, C.bg)
        -- the screen's top line: the car's name and plate, the status
        local name = if car and car.name ~= "" then car.name else ""
        if state and state.selected and state.plate ~= "" then
            T(state.plate, lx + lw - 20 * s, ly + 18 * s, { size = 20 * s, face = "bold", color = C.muted, align = "right" })
        end
        T(if name ~= "" then name else tr("app"), lx + 20 * s, ly + 14 * s,
            { size = 28 * s, face = "bold", color = C.white, max_width = lw * 0.62 })
        local st, col = status_line()
        Draw.shape("circle", lx + 22 * s, ly + 58 * s, 10 * s, 10 * s, col)
        T(st, lx + 40 * s, ly + 52 * s, { size = 20 * s, color = col, max_width = lw - 60 * s })
        -- a move's progress
        if state and state.air.transition then
            Draw.rect(lx + 20 * s, ly + 84 * s, lw - 40 * s, 5 * s, C.accent_dim)
            Draw.rect(lx + 20 * s, ly + 84 * s, (lw - 40 * s) * math.clamp(state.air.progress / 1000, 0, 1), 5 * s, C.accent)
        end
        draw_car(lx, ly + 92 * s, lw, 296 * s, s)
        draw_presets(rows[1], lx + 14 * s, ly + 400 * s, lw - 28 * s, 118 * s, s, sel[1] == 1, sel[2])
        if note_text ~= "" and clock < note_until then
            draw_note(lx + 30 * s, ly + 100 * s, lw - 60 * s, 54 * s, s)
        end
        draw_crt(lx, ly, lw, lh, s)

        -- 0.3.1: below the screen, on the rubber, the part the badge has chosen, always the same way:
        -- two pads of two grey keys, the badge between them; each pad's name on the left, its value
        -- (or each word key's state) on the right.
        local kx, kw, kh = X + W / 2 - 104 * s, 208 * s, 66 * s
        local top = by + bh + 24 * s
        local part = parts()[app.part]
        Draw.round_rect(X + 40 * s, top - 8 * s, W - 80 * s, 2 * kh + 26 * s, 60 * s, C.rubber)
        Draw.round_rect(X + 40 * s, top + 2 * kh + 92 * s, W - 80 * s, 2 * kh + 26 * s, 60 * s, C.rubber)
        Draw.round_rect(kx - 14 * s, top - 8 * s, kw + 28 * s, 4 * kh + 126 * s, 30 * s, C.rubber_hi)
        local ys = { top, top + kh + 10 * s, top + 2 * kh + 28 * s, top + 2 * kh + 100 * s, top + 3 * kh + 110 * s }
        local right = X + W - (kx + kw + 30 * s) - 52 * s -- room right of the keys
        -- 0.3.8: the room left and right of the keys on the rubber, and the LCD windows in their middle
        local lcx = (X + 40 * s + kx - 14 * s) / 2
        local rcx = (kx + kw + 14 * s + X + W - 40 * s) / 2
        -- 0.3.9: clear of the rubber's rounded ends and of the keys' column, the same room on both sides
        local lcd_w = math.min(kx - 14 * s - (X + 40 * s) - 2 * 28 * s, 170 * s)
        for r = 2, #rows do
            local row = rows[r]
            local y = ys[r - 1]
            local chosen = sel[1] == r
            if row.kind == "badge" then
                -- the badge in the middle: black, the name in white, a red line under it
                local h = 56 * s
                box(kx + 10 * s, y, kw - 20 * s, h, 12 * s, if chosen then C.key_down else C.case, if chosen then C.accent else nil, s)
                Draw.rect(kx + 30 * s, y + h - 12 * s, kw - 60 * s, 4 * s, C.accent)
                T("STANCE", kx + kw / 2, y + 8 * s, { size = 28 * s, face = "bold", color = C.white, align = "center",
                    tracking = 3 * s })
                local col = if chosen then C.white else C.muted
                T(tr(if part == "auto" or part == "profile" then part else "part_" .. part), rcx, y + 16 * s,
                    { size = 20 * s, face = "bold", color = col, align = "center", max_width = lcd_w + 40 * s })
                T(app.part .. "/" .. #parts(), lcx, y + 16 * s, { size = 20 * s, face = "bold", color = col, align = "center" })
            elseif row.kind == "key" then
                local down = chosen and ((key_rep ~= nil and key_rep.row == r)
                    or (key_flash ~= nil and key_flash.row == r and clock < key_flash.until_t))
                draw_key(kx, y, kw, kh, s, row, chosen, down)
                if row.text and row.value ~= "" then
                    lcd(row.value, rcx, y + kh / 2, lcd_w, s, chosen)
                end
            end
        end
        -- each pad's name on the left; an arrow pad's value on the right, between its keys
        for _, p in { { 2, ys[1] }, { 5, ys[4] } } do
            local row = rows[p[1]]
            if row and row.kind == "key" then
                local y = p[2] + kh + 5 * s -- 0.3.10: the middle of its rubber (its top 8 above, 2 keys and 10 between, 18 under)
                local on = sel[1] == p[1] or sel[1] == p[1] + 1
                lcd(caps(row.label), lcx, y, lcd_w, s, on)
                if not row.text then
                    lcd(row.value, rcx, y, lcd_w, s, on)
                end
            end
        end
    end

    local function draw_page(X: number, Y: number, W: number, H: number)
        local s = W / 618
        if clock < app.splash_until then
            draw_splash(X, Y, W, H, s)
            return
        end
        local page = app.page
        local rows = build(page)
        local sel = sel_of(page)
        sel[1] = math.clamp(sel[1], 1, #rows)
        local row = rows[sel[1]]

        if page == "home" then
            draw_controller(X, Y, W, H, s, rows, sel)
        else
            -- the inner pages: the controller's screen over the whole display, in its bezel
            Draw.rect(X, Y, W, H, C.case)
            Draw.round_rect(X + 14 * s, Y + 20 * s, W - 28 * s, H - 40 * s, 26 * s, C.bezel)
            Draw.round_rect(X + 22 * s, Y + 28 * s, W - 44 * s, H - 56 * s, 18 * s, C.bg)
            local top = Y + 52 * s
            Draw.shape("chevron_left", X + 30 * s, top + 4 * s, 30 * s, 30 * s, C.white)
            T(title_of(page), X + 66 * s, top, { size = 34 * s, face = "bold", color = C.white, max_width = W * 0.55 })
            if state and state.selected and state.plate ~= "" then
                T(state.plate, X + W - 42 * s, top + 8 * s, { size = 22 * s, face = "bold", color = C.muted, align = "right" })
            end
            local st, col = status_line()
            Draw.shape("circle", X + 42 * s, top + 54 * s, 12 * s, 12 * s, col)
            T(st, X + 62 * s, top + 48 * s, { size = 22 * s, color = col, max_width = W - 100 * s })

            local y = top + 90 * s
            local x, w = X + 36 * s, W - 72 * s
            if page == "auto" and state and state.air.automatic then
                local m = state.air.motion
                local word = tr(({ [0] = "st_wait", [1] = "st_stopped", [2] = "st_moving", [3] = "st_parked" })[m] or "st_wait")
                y += 8 * s
                T(tr("state", word), x, y, { size = 22 * s, color = C.accent, max_width = w })
                y += 32 * s
                if state.air.manual then
                    T(tr("manual"), x, y, { size = 20 * s, color = C.muted, max_width = w })
                    y += 30 * s
                end
                y += 6 * s
            end

            local bottom = Y + H - 96 * s
            for i, r in rows do
                local h = if r.kind == "tiles" then 76 * s else 84 * s
                if y + h > bottom then
                    break
                end
                local chosen = i == sel[1]
                if r.kind == "value" then
                    draw_value_row(r, x, y, w, h, s, chosen)
                else
                    draw_buttons(r, x, y, w, h, s, chosen, sel[2], r.kind == "tiles")
                end
                y += h + 12 * s
            end
        end

        -- a message for a few seconds, else what the buttons do here
        -- (on the controller it is shown in its screen; the hint waits meanwhile)
        if note_text ~= "" and clock < note_until then
            if page ~= "home" then
                draw_note(X + 36 * s, Y + H - 96 * s, W - 72 * s, 54 * s, s)
            end
        elseif row then
            T(hint_for(row), X + W / 2, Y + H - 76 * s, { size = 19 * s, color = C.muted, align = "center", max_width = W - 60 * s })
        end
    end
    self.draw_page = draw_page

    local render_default: number? = nil
    local function draw_step(dt: number)
        if not app.open then
            return
        end
        Draw.begin_frame(dt)
        local sw, sh = screen_size()
        Draw.set_screen(sw, sh)
        if app.mode == "phone" then
            if not phone_attach() then
                log("the phone's display is out of reach now: the app is drawn over the phone")
                app.mode = "screen"
            else
                if render_default == nil then
                    local ok, id = call("HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID", "->i32")
                    render_default = if ok and type(id) == "number" then id else 0
                end
                Draw.set_screen(RT_W, RT_H)
                call("HUD::SET_TEXT_RENDER_ID", "i32->", phone.rt)
                local ok, err = pcall(draw_page, 0, 0, Draw.width(), 1080)
                call("HUD::SET_TEXT_RENDER_ID", "i32->", render_default)
                if ok and phone.on == nil then
                    phone.warm += 1
                end
                Draw.set_screen(sw, sh)
                if not ok then
                    log_once("draw", "drawing the app failed: " .. tostring(err))
                end
            end
        end
        if app.mode == "screen" then
            local x, y, w, h = phone_box(sw, sh)
            if x == nil then
                -- where the display is with the phone held up (measured on a 16:9 screen in Trailer Hoes)
                x, y, w, h = sw * 0.505, sh * 0.115, sw * 0.205, sh * 0.70
            end
            local k = 1080 / sh
            local ok, err = pcall(draw_page, x * k, (y :: number) * k, (w :: number) * k, (h :: number) * k)
            if not ok then
                log_once("draw", "drawing the app failed: " .. tostring(err))
            end
        end
        Draw.end_frame()
        if test.count then
            test.count(Draw.count())
        end
    end

    -- ---------------------------------------------------------- language

    local lang_timer, lang_raw = -1.0, "unset" :: any
    local function language_step(dt: number)
        lang_timer -= dt
        if lang_timer > 0 then
            return
        end
        lang_timer = 5
        local ok, n = call("LOCALIZATION::GET_CURRENT_LANGUAGE", "->i32")
        if not ok then
            n = nil
        end
        if n ~= lang_raw then
            lang_raw = n
            App.set_language(App.language_from_game(n))
        end
    end

    -- ---------------------------------------------------------- the icon

    local app_id: number? = nil
    local icon_next = 0.0 -- clock time of the next try to put the icon on the phone

    -- 0.3.17: an app of its own with its own icon, as any. The phone has room for one mod icon (16 places,
    -- the game's own apps take 15); with the phone folder (vise-apps) installed this icon goes into the
    -- folder, with any other mod app. Nothing here is needed for it.
    local function icon_step(): boolean
        local ph = phone_api()
        if ph == nil then
            return false
        end
        if type(ph.app_poll) ~= "function" then
            log_once("old", "this VISE does not report the phone icon (needs VISE 0.5.0): no app")
            return false
        end
        -- VISE takes an app only with a picture for its icon (0.1.1: without one it answered invalid_arg);
        -- tried again every 5 s until the phone has it
        if app_id == nil and clock >= icon_next then
            icon_next = clock + 5
            local okp, key, why = pcall(vise.gameui.picture_load, "lib/vise_stance_icon.png", "vise_stance_icon")
            if not (okp and type(key) == "string") then
                log_once("icon", "icon picture scripts/lib/vise_stance_icon.png not loaded ("
                    .. tostring(if okp then why else key) .. "): no app on the phone yet")
                return false
            end
            local ok, id, err = pcall(ph.app_add, "vise_stance", tr("app"), key)
            if ok and type(id) == "number" then
                app_id = id
                log(App.VERSION .. ": phone icon added")
            else
                log_once("noadd", "phone icon not added: " .. tostring(if ok then err else id) .. " (trying again)")
            end
        end
        if app_id == nil then
            return false
        end
        local ok, n = pcall(ph.app_poll, app_id)
        return ok and type(n) == "number" and n > 0
    end

    -- ---------------------------------------------------------- the parts from Mod settings (0.5.0)

    local function take_parts(p: any)
        if type(p) ~= "table" then
            return
        end
        local said = {}
        for _, k in PARTS do
            if type(p[k]) == "boolean" then
                offered[k] = p[k]
            end
            if not offered[k] then
                table.insert(said, k)
            end
        end
        offered_list = nil
        log("parts from Mod settings: " .. (if #said > 0 then "off: " .. table.concat(said, ", ") else "all on"))
        parts_heard = true
    end

    if type(vise.events) == "table" and type(vise.events.on) == "function" then
        pcall(vise.events.on, "vise_stance.parts", take_parts)
    end

    -- asks the settings script for the parts: every 2 s, 10 times, until it answers
    local function parts_step()
        if parts_heard or parts_asked >= 10 or clock < parts_ask_at then
            return
        end
        if type(vise.events) ~= "table" or type(vise.events.emit) ~= "function" then
            parts_asked = 10
        else
            parts_asked += 1
            parts_ask_at = clock + 2
            pcall(vise.events.emit, "vise_stance.parts?", App.VERSION)
        end
        if parts_asked >= 10 then
            log("scripts/vise_stance_settings.luau did not answer: camber and wheel width stay off "
                .. "(with that script they are switched in the game's Settings, tab Mod settings)")
        end
    end

    -- ---------------------------------------------------------- tick

    function self.tick(dt: number)
        if type(dt) ~= "number" or dt ~= dt or dt < 0 then
            return
        end
        clock += math.min(dt, 1)
        stale += math.min(dt, 1)
        -- One input owner at a time: F6 takes priority over phone navigation.
        if type(cfg.panel_visible) == "function" and cfg.panel_visible() then
            if app.open then close_app() flush() end
            return
        end
        if not vise.native.available() then
            return
        end
        language_step(dt)
        parts_step()
        local launched = icon_step()

        if app.open or #pending > 0 then
            read_state()
        end
        if app.open then
            car_step()
        elseif car then
            car = nil -- scanned again next time: you may have changed it in the meantime
        end
        if app.open and state and state.feedback ~= self.last_feedback then
            self.last_feedback = state.feedback
            local t = App.feedback_text(state.feedback)
            if t then
                note(t)
            end
        end

        if app.open then
            local s_ok = phone_is_open()
            app_input() -- reads the game's menu buttons before they are switched off below
            block_controls()
            if app.open and not s_ok then
                close_app()
            end
        else
            if app.release then
                if pad_down("A") or pad_down("B") then
                    block_controls() -- the phone does not take the button that closed the app
                else
                    app.release = false
                end
            end
            if launched then
                open_app()
            end
        end
        flush()
        draw_step(dt)
    end

    function self.unload(reason: string)
        if reason ~= "shutdown" then
            phone_detach()
            if app_id then
                pcall(vise.gameui.phone.app_remove, app_id)
            end
        end
        flush()
    end

    -- for the offline tests
    self.app = app
    self.state = function()
        return state
    end
    self.pending = function()
        return pending
    end
    return self
end

return App
