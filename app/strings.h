// The interface's texts in 8 languages: English, Danish, German, Spanish, French, Swedish, Norwegian, Russian.
#pragma once
#include <string_view>

namespace vey {

inline constexpr const char *kLanguages[8] = { "en", "da", "de", "es", "fr", "sv", "nb", "ru" };
inline constexpr const char *kLanguageNames[8] = { "English", "Dansk", "Deutsch", "Español", "Français", "Svenska", "Norsk", "Русский" };

struct Text { const char *in[8]; };
#define T(name, en, da, de, es, fr, sv, nb, ru) inline constexpr Text name{ { en, da, de, es, fr, sv, nb, ru } };
namespace tr {
T(headline, "What do you want to play?", "Hvad vil du spille?", "Was möchtest du spielen?", "¿A qué quieres jugar?", "À quoi veux-tu jouer ?", "Vad vill du spela?", "Hva vil du spille?", "Во что хотите поиграть?")
T(games, "Games", "Spil", "Spiele", "Juegos", "Jeux", "Spel", "Spill", "Игры")
T(gamesSub, "The games installed on this console", "Spillene på denne konsol", "Die Spiele auf dieser Konsole", "Los juegos de esta consola", "Les jeux installés sur cette console", "Spelen på den här konsolen", "Spillene på denne konsollen", "Игры, установленные на этой консоли")
T(gen, "Frame generation", "Frame generation", "Frame Generation", "Generación de fotogramas", "Génération d'images", "Bildgenerering", "Bildegenerering", "Генерация кадров")
T(genSub, "See 30 fps become 60 or 120", "Se 30 fps blive til 60 eller 120", "Aus 30 fps werden 60 oder 120", "Mira cómo 30 fps pasan a 60 o 120", "Vois 30 i/s devenir 60 ou 120", "Se 30 fps bli 60 eller 120", "Se 30 fps bli til 60 eller 120", "Смотрите, как 30 к/с становятся 60 или 120")
T(settings, "Settings", "Indstillinger", "Einstellungen", "Ajustes", "Réglages", "Inställningar", "Innstillinger", "Настройки")
T(settingsSub, "Theme, language and music", "Tema, sprog og musik", "Design, Sprache und Musik", "Tema, idioma y música", "Thème, langue et musique", "Tema, språk och musik", "Tema, språk og musikk", "Тема, язык и музыка")
T(tryTitle, "Try frame generation", "Prøv frame generation", "Frame Generation ausprobieren", "Prueba la generación de fotogramas", "Essaie la génération d'images", "Prova bildgenerering", "Prøv bildegenerering", "Попробуйте генерацию кадров")
T(trySub, "A drive through a neon street, made to be hard: without generated frames on the left, with them on the right.",
  "En køretur gennem en neongade, der er lavet til at være svær: uden genererede billeder til venstre, med dem til højre.",
  "Eine Fahrt durch eine Neonstraße, absichtlich schwierig: links ohne erzeugte Bilder, rechts mit ihnen.",
  "Un paseo por una calle de neón, hecho para ser difícil: a la izquierda sin fotogramas generados, a la derecha con ellos.",
  "Un trajet dans une rue de néons, difficile exprès : sans images générées à gauche, avec à droite.",
  "En tur genom en neongata, gjord för att vara svår: utan genererade bilder till vänster, med dem till höger.",
  "En kjøretur gjennom en neongate, laget for å være vanskelig: uten genererte bilder til venstre, med dem til høyre.",
  "Поездка по неоновой улице, нарочно сложная: слева без сгенерированных кадров, справа с ними.")
T(choose, "Choose", "Vælg", "Auswählen", "Elegir", "Choisir", "Välj", "Velg", "Выбрать")
T(back, "Back", "Tilbage", "Zurück", "Atrás", "Retour", "Tillbaka", "Tilbake", "Назад")
T(themeHint, "Theme", "Tema", "Design", "Tema", "Thème", "Tema", "Tema", "Тема")
T(musicHint, "Music", "Musik", "Musik", "Música", "Musique", "Musik", "Musikk", "Музыка")
T(quit, "Quit VeyAmux", "Afslut VeyAmux", "VeyAmux beenden", "Salir de VeyAmux", "Quitter VeyAmux", "Avsluta VeyAmux", "Avslutt VeyAmux", "Закрыть VeyAmux")
T(start, "Start", "Start", "Starten", "Iniciar", "Lancer", "Starta", "Start", "Запустить")
T(again, "Look again", "Prøv igen", "Erneut suchen", "Buscar de nuevo", "Chercher à nouveau", "Sök igen", "Prøv igjen", "Искать снова")
T(looking, "Looking for your games …", "Leder efter dine spil …", "Deine Spiele werden gesucht …", "Buscando tus juegos…", "Recherche de tes jeux…", "Söker efter dina spel …", "Leter etter spillene dine …", "Поиск игр…")
T(noHelper, "VeyAmux's helper is not running", "VeyAmux' hjælper kører ikke", "VeyAmux' Helfer läuft nicht", "El ayudante de VeyAmux no está activo", "L'assistant de VeyAmux n'est pas lancé", "VeyAmux hjälpare körs inte", "Hjelperen til VeyAmux kjører ikke", "Помощник VeyAmux не запущен")
T(noHelperSub, "Load veyamuxd.elf with your payload loader once after each start of the console. It lists the installed games and starts the one you pick.",
  "Indlæs veyamuxd.elf med din payload-loader én gang, hver gang konsollen er startet. Den finder de installerede spil og starter det, du vælger.",
  "Lade veyamuxd.elf nach jedem Start der Konsole einmal mit deinem Payload-Loader. Er findet die installierten Spiele und startet das gewählte.",
  "Carga veyamuxd.elf con tu cargador de payloads una vez tras cada arranque de la consola. Muestra los juegos instalados e inicia el que elijas.",
  "Charge veyamuxd.elf avec ton chargeur de payloads une fois après chaque démarrage de la console. Il liste les jeux installés et lance celui que tu choisis.",
  "Ladda veyamuxd.elf med din payload-laddare en gång efter varje start av konsolen. Den hittar de installerade spelen och startar det du väljer.",
  "Last inn veyamuxd.elf med payload-lasteren din én gang etter hver oppstart av konsollen. Den finner de installerte spillene og starter det du velger.",
  "Загружайте veyamuxd.elf загрузчиком payload один раз после каждого включения консоли. Он показывает установленные игры и запускает выбранную.")
T(noGames, "No installed games were found", "Der blev ikke fundet installerede spil", "Keine installierten Spiele gefunden", "No se encontraron juegos instalados", "Aucun jeu installé trouvé", "Inga installerade spel hittades", "Fant ingen installerte spill", "Установленные игры не найдены")
T(starting, "Starting …", "Starter …", "Wird gestartet …", "Iniciando…", "Lancement…", "Startar …", "Starter …", "Запуск…")
T(refused, "The game could not be started", "Spillet kunne ikke startes", "Das Spiel konnte nicht gestartet werden", "No se pudo iniciar el juego", "Le jeu n'a pas pu être lancé", "Spelet kunde inte startas", "Spillet kunne ikke startes", "Не удалось запустить игру")
T(without, "Without", "Uden", "Ohne", "Sin", "Sans", "Utan", "Uten", "Без")
T(with, "With VeyAmux", "Med VeyAmux", "Mit VeyAmux", "Con VeyAmux", "Avec VeyAmux", "Med VeyAmux", "Med VeyAmux", "С VeyAmux")
T(gameRate, "Game", "Spil", "Spiel", "Juego", "Jeu", "Spel", "Spill", "Игра")
T(factor, "Frames", "Billeder", "Bilder", "Fotogramas", "Images", "Bilder", "Bilder", "Кадры")
T(split, "Compare", "Sammenlign", "Vergleich", "Comparar", "Comparer", "Jämför", "Sammenlign", "Сравнение")
T(slow, "Slow motion", "Slowmotion", "Zeitlupe", "Cámara lenta", "Ralenti", "Slow motion", "Sakte film", "Замедление")
T(perFrame, "per generated frame", "pr. genereret billede", "pro erzeugtem Bild", "por fotograma generado", "par image générée", "per genererad bild", "per generert bilde", "на сгенерированный кадр")
T(noNetwork, "Frame generation could not start", "Frame generation kunne ikke starte", "Frame Generation konnte nicht starten", "No se pudo iniciar la generación de fotogramas", "La génération d'images n'a pas pu démarrer", "Bildgenereringen kunde inte starta", "Bildegenereringen kunne ikke starte", "Не удалось запустить генерацию кадров")
T(theme, "Theme", "Tema", "Design", "Tema", "Thème", "Tema", "Tema", "Тема")
T(language, "Language", "Sprog", "Sprache", "Idioma", "Langue", "Språk", "Språk", "Язык")
T(music, "Start music", "Startmusik", "Startmusik", "Música de inicio", "Musique d'accueil", "Startmusik", "Startmusikk", "Музыка")
T(volume, "Music volume", "Musikkens lydstyrke", "Musiklautstärke", "Volumen de la música", "Volume de la musique", "Musikvolym", "Musikkvolum", "Громкость музыки")
T(moving, "Moving background", "Levende baggrund", "Bewegter Hintergrund", "Fondo animado", "Fond animé", "Rörlig bakgrund", "Levende bakgrunn", "Живой фон")
T(on, "On", "Til", "Ein", "Sí", "Oui", "På", "På", "Вкл.")
T(off, "Off", "Fra", "Aus", "No", "Non", "Av", "Av", "Выкл.")
}  // namespace tr
#undef T

}  // namespace vey
