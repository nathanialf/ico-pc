/*
 * port/ui/strings_ru_cobra838.c
 *
 * The port's UI strings and the game's own menu words (every disc) in Russian,
 * translated by cobra838 (GitHub PR 180's port/ui/strings_ru.c), UTF-8: a
 * community translation (strings.h UI_LANG_COMMUNITY_FIRST,
 * docs/TRANSLATING.md).  An id his table leaves in English, one newer than
 * his table, one whose English changed since, or a note longer than its
 * space is NULL and takes English at run time (strings.c ui_str_in).
 */
#include <stddef.h>

#include "strings.h"

const char *const ui_strings_ru_cobra838[UI_STR_COUNT] = {
    [UI_STR_NONE] = "",
    [UI_STR_SETTINGS] = "Настройки",
    [UI_STR_SECTION_DISPLAY] = "Экран",
    [UI_STR_SECTION_CONTROLS] = "Управление",
    [UI_STR_SECTION_GAMEPLAY] = "Игровой процесс",
    [UI_STR_SECTION_LANGUAGE] = "Язык",
    [UI_STR_BACK] = "Назад",
    [UI_STR_ON] = "Вкл.",
    [UI_STR_OFF] = "Выкл.",
    [UI_STR_OPT_PRESET] = "Предустановка",
    [UI_STR_VAL_ORIGINAL] = "Оригинал",
    [UI_STR_VAL_ENHANCED] = "Улучшенный",
    [UI_STR_OPT_FULLSCREEN] = "Полноэкранный режим",
    [UI_STR_OPT_RESOLUTION] = "Разрешение",
    [UI_STR_OPT_ASPECT] = "Соотношение сторон",
    [UI_STR_OPT_VSYNC] = "Вертикальная синхронизация",
    [UI_STR_OPT_FILTERING] = "Фильтрация текстур",
    [UI_STR_OPT_FULL_HEIGHT] = "Полноразмерная картинка",
    [UI_STR_OPT_MIRROR] = "Зеркальный режим",
    [UI_STR_OPT_REMAP] = "Переназначение управления",
    [UI_STR_OPT_MOUSE_CAMERA] = "Камера мышью",
    [UI_STR_OPT_VIBRATION] = "Вибрация",
    [UI_STR_OPT_STICK_FIX] = "Исправление аналогового стика",
    [UI_STR_OPT_YORDA] = "Тени не похищают Йорду",
    [UI_STR_OPT_YORDA_NOTE] =
        "Для более спокойного прохождения. Йорду все еще могут похитить в некоторых постановочных сценах.",
    [UI_STR_OPT_PIT_TIME] = "Время на спасение Йорды",
    [UI_STR_OPT_PIT_TIME_NOTE] = NULL, /* says something else than the English: English */
    [UI_STR_OPT_SHADOW_SPEED] = "Скорость теней",
    [UI_STR_OPT_SHADOW_SPEED_NOTE] =
        "Меняет скорость ходьбы, бега и полета теней. Частота их атак не меняется.",
    [UI_STR_VAL_SPEED_SLOWER] = "Медленные",
    [UI_STR_VAL_SPEED_FASTER] = "Быстрые",
    [UI_STR_VAL_SPEED_FASTEST] = "Очень быстрые",
    [UI_STR_LANG_EN] = NULL, /* English in his table: English */
    [UI_STR_LANG_FR] = NULL, /* English in his table: English */
    [UI_STR_LANG_DE] = NULL, /* English in his table: English */
    [UI_STR_LANG_IT] = NULL, /* English in his table: English */
    [UI_STR_LANG_ES] = NULL, /* English in his table: English */
    [UI_STR_LANG_JA] = NULL, /* English in his table: English */
    [UI_STR_OPT_DEVELOPER_MODE] = "Режим разработчика",
    [UI_STR_DEVELOPER_NOTE] = "В режиме разработчика достижения будут отключены.",
    [UI_STR_POPUP_TEST_TITLE] = "Тестовое всплывающее сообщение",
    [UI_STR_POPUP_TEST_BODY] = "Текст для проверки: Éléphant, Größe, señor, città, cœur",
    [UI_STR_SECTION_AUDIO] = "Звук",
    [UI_STR_SECTION_ACHIEVEMENTS] = "Достижения",
    [UI_STR_OPT_VOLUME] = "Громкость",
    [UI_STR_OPT_MOUSE_SENS] = "Чувствительность мыши",
    [UI_STR_OPT_VIDEO_MODE] = "Режим видео",
    [UI_STR_VAL_PAL50] = "50 Гц",
    [UI_STR_VAL_60HZ] = "60 Гц",
    [UI_STR_OPT_FRAMERATE] = "Частота кадров",
    [UI_STR_VAL_WINDOW] = "Окно",
    [UI_STR_VAL_AUTO] = "Авто",
    [UI_STR_VAL_TRILINEAR] = "Трилинейная",
    [UI_STR_VAL_ANISOTROPIC] = "Анизотропная",
    [UI_STR_LANGUAGE_NOTE] = "Субтитры и внутриигровой текст изменятся при следующей загрузке.",
    [UI_STR_OPT_MENU_LANGUAGE] = "Язык меню",
    [UI_STR_MENU_LANGUAGE_NOTE] =
        "Задает язык меню, подсказок фоторежима и сообщений. Язык субтитров игры определяется диском.",
    [UI_STR_OPT_DISC] = "Диск",
    [UI_STR_DISC_NOTE] =
        "Если установлено несколько дисков, выберите, с какого запускать игру. Изменение вступит в силу при следующем запуске.",
    [UI_STR_DISC_PAL] = NULL,   /* English in his table: English */
    [UI_STR_DISC_JPN] = NULL,   /* English in his table: English */
    [UI_STR_DISC_KOR] = NULL,   /* English in his table: English */
    [UI_STR_DISC_NTSC] = NULL,  /* English in his table: English */
    [UI_STR_DISC_AUG6] = NULL,  /* English in his table: English */
    [UI_STR_DISC_JUN26] = NULL, /* English in his table: English */
    [UI_STR_DISC_CN] = NULL,    /* English in his table: English */
    [UI_STR_REMAP_KEYBOARD] = "Клавиатура",
    [UI_STR_REMAP_GAMEPAD] = "Контроллер",
    [UI_STR_REMAP_HINT] = "Крест: изменить    Квадрат: очистить    Треугольник: назад",
    [UI_STR_REMAP_HINT_CIRCLE] = "Круг: изменить    Квадрат: очистить    Треугольник: назад",
    [UI_STR_REMAP_MENU_NOTE] =
        "В меню кнопки контроллера и крестовине обозначаются по их расположению",
    [UI_STR_REMAP_PRESS] = "Нажмите клавишу или кнопку…",
    [UI_STR_REMAP_RESET] = "Сбросить настройки",
    [UI_STR_OPT_TOUCH_MODE] = "Сенсорное управление",
    [UI_STR_OPT_TOUCH_SIZE] = "Размер сенсорных кнопок",
    [UI_STR_OPT_TOUCH_OPACITY] = "Прозрачность сенсорных кнопок",
    [UI_STR_VAL_ALWAYS] = "Всегда",
    [UI_STR_VAL_SMALL] = "Маленький",
    [UI_STR_VAL_MEDIUM] = "Средний",
    [UI_STR_VAL_LARGE] = "Большой",
    [UI_STR_TOUCH_NOTE] =
        "Экранные кнопки управления. В режиме «Авто» они скрываются при подключении контроллера.",
    [UI_STR_BTN_CROSS] = "Крест",
    [UI_STR_BTN_CIRCLE] = "Круг",
    [UI_STR_BTN_SQUARE] = "Квадрат",
    [UI_STR_BTN_TRIANGLE] = "Треугольник",
    [UI_STR_BTN_START] = "Старт",
    [UI_STR_BTN_SELECT] = "Выбор",
    [UI_STR_BTN_DPAD] = "Крестовина",
    [UI_STR_STICK_LEFT] = "Левый стик",
    [UI_STR_STICK_RIGHT] = "Правый стик",
    [UI_STR_DIR_UP] = "вверх",
    [UI_STR_DIR_DOWN] = "вниз",
    [UI_STR_DIR_LEFT] = "влево",
    [UI_STR_DIR_RIGHT] = "вправо",
    [UI_STR_PAD_SOUTH] = "Юг",
    [UI_STR_PAD_EAST] = "Восток",
    [UI_STR_PAD_WEST] = "Запад",
    [UI_STR_PAD_NORTH] = "Север",
    [UI_STR_PAD_BACK] = "Назад",
    [UI_STR_PAD_START] = "Старт",
    [UI_STR_PAD_L3] = NULL, /* English in his table: English */
    [UI_STR_PAD_R3] = NULL, /* English in his table: English */
    [UI_STR_PAD_L1] = NULL, /* English in his table: English */
    [UI_STR_PAD_R1] = NULL, /* English in his table: English */
    [UI_STR_PAD_DPAD_UP] = "Крестовина вверх",
    [UI_STR_PAD_DPAD_DOWN] = "Крестовина вниз",
    [UI_STR_PAD_DPAD_LEFT] = "Крестовина влево",
    [UI_STR_PAD_DPAD_RIGHT] = "Крестовина вправо",
    [UI_STR_PAD_L2] = NULL, /* English in his table: English */
    [UI_STR_PAD_R2] = NULL, /* English in his table: English */
    [UI_STR_PAD_LSTICK_LEFT] = "Левый стик влево",
    [UI_STR_PAD_LSTICK_RIGHT] = "Левый стик вправо",
    [UI_STR_PAD_LSTICK_UP] = "Левый стик вверх",
    [UI_STR_PAD_LSTICK_DOWN] = "Левый стик вниз",
    [UI_STR_PAD_RSTICK_LEFT] = "Правый стик влево",
    [UI_STR_PAD_RSTICK_RIGHT] = "Правый стик вправо",
    [UI_STR_PAD_RSTICK_UP] = "Правый стик вверх",
    [UI_STR_PAD_RSTICK_DOWN] = "Правый стик вниз",
    [UI_STR_VAL_UNCAPPED] = "Без ограничений",
    [UI_STR_FPS_UNIT] = "кадр/с",
    [UI_STR_VIDEO_MODE_TITLE_ONLY] = "только в главном меню",
    [UI_STR_ACH_LOCKED] = "Заблокировано",
    [UI_STR_MIRROR_SCREEN] = "Игра отображается зеркально. Выбор сохраняется в файлах сохранения.",
    [UI_STR_OPT_NEWGAME_PLUS] = "Новая игра+",
    [UI_STR_NEWGAME_PLUS_SCREEN] =
        "Диалоги Йорды будут отображаться с переводом, а концовка и предметы отличаться от оригинала. Работает и при первом прохождении.",
    [UI_STR_NEWGAME_START] = "Начать",
    [UI_STR_NEWGAME_START_SCREEN] = "Начинает новую игру с выбранными выше настройками.",
    [UI_STR_OPT_CRT] = "ЭЛТ-фильтр",
    [UI_STR_OPT_CRT_STRENGTH] = "Сила ЭЛТ-фильтра",
    [UI_STR_OPT_TONE_GAMMA] = NULL,      /* newer than the translation: English */
    [UI_STR_OPT_TONE_BRIGHTNESS] = NULL, /* newer than the translation: English */
    [UI_STR_OPT_TONE_CONTRAST] = NULL,   /* newer than the translation: English */
    [UI_STR_OPT_TONE_SATURATION] = NULL, /* newer than the translation: English */
    [UI_STR_OPT_TONE_NOTE] = NULL,       /* newer than the translation: English */
    [UI_STR_VAL_CRT_SCANLINES] = "Линии развертки",
    [UI_STR_VAL_CRT_CONSUMER] = "Бытовой телевизор",
    [UI_STR_VAL_CRT_TRINITRON] = NULL, /* English in his table: English */
    [UI_STR_VAL_CRT_PVM] = NULL,       /* English in his table: English */
    [UI_STR_VAL_CRT_SHADOW] = "Теневая маска",
    [UI_STR_VAL_CUSTOM] = "Пользовательский",
    [UI_STR_RESOLUTION_CRT_NOTE] =
        "ЭЛТ-фильтр: собственные пиксели PS2, масштаб 1x при включенном фильтре.",
    [UI_STR_QUIT_DESKTOP] = "Выйти на рабочий стол",
    [UI_STR_QUIT_CONFIRM] = "Хотите выйти на рабочий стол?",
    [UI_STR_OPT_CIRCLE_BACK] = "Кнопка «Круг» — назад",
    [UI_STR_CIRCLE_BACK_NOTE] =
        "Кнопки «Круг» (B на контроллере) и «Треугольник» возвращает назад.",
    [UI_STR_MT_LANG_ENGLISH] = "АНГЛИЙСКИЙ",
    [UI_STR_MT_LANG_FRANCAIS] = "ФРАНЦУЗСКИЙ",
    [UI_STR_MT_LANG_DEUTSCH] = "НЕМЕЦКИЙ",
    [UI_STR_MT_LANG_ITALIANO] = "ИТАЛЬЯНСКИЙ",
    [UI_STR_MT_LANG_ESPANOL] = "ИСПАНСКИЙ",
    [UI_STR_MT_HZ50] = "50 Гц",
    [UI_STR_MT_HZ60] = "60 Гц",
    [UI_STR_MT_NO_CARD] = "Карта памяти (PS2) не вставлена",
    [UI_STR_MT_NEED_START] = "Для сохранения игры\nтребуется не менее 360 КБ.\nНачать игру?",
    [UI_STR_MT_NO_SPACE_START] =
        "На карте памяти (PS2)\nнедостаточно свободного места.\nДля сохранения игры\nтребуется не менее 360 КБ.\nНачать игру?",
    [UI_STR_MT_YES] = "Да",
    [UI_STR_MT_NO] = "Нет",
    [UI_STR_MT_VIBRATION] = "Вибрация",
    [UI_STR_MT_ACTIVATE] = "Включить",
    [UI_STR_MT_DEACTIVATE] = "Выключить",
    [UI_STR_MT_CONTINUE] = "Продолжить",
    [UI_STR_MT_NEW_GAME] = "Новая игра",
    [UI_STR_MT_DO_NOT_REMOVE] = "Не извлекайте карту памяти (PS2)\nи не выключайте консоль",
    [UI_STR_MT_ACCESSING] = "Доступ к карте",
    [UI_STR_MT_LOC_OLD_BRIDGE] = "Старый мост",
    [UI_STR_MT_LOC_TROLLEY_A] = "Вагонетка 2",
    [UI_STR_MT_LOC_MAIN_GATE] = "Главные ворота",
    [UI_STR_MT_LOC_GRAVEYARD] = "Кладбище",
    [UI_STR_MT_LOC_WINDMILL] = "Ветряная мельница",
    [UI_STR_MT_LOC_STONE_PILLAR] = "Каменная колонна",
    [UI_STR_MT_LOC_EAST_ARENA] = "Восточная арена",
    [UI_STR_MT_LOC_EAST_REFLECTOR] = "Вост. отражатель",
    [UI_STR_MT_LOC_WATERFALL] = "Водопад",
    [UI_STR_MT_LOC_GONDOLA] = "Гондола",
    [UI_STR_MT_LOC_WATER_TOWER] = "Водохранилище",
    [UI_STR_MT_LOC_WEST_IDOL_STAIRS] = "Западная лестница идола",
    [UI_STR_MT_LOC_TROLLEY_B] = "Вагонетка 1",
    [UI_STR_MT_LOC_CRANE] = "Подъемный кран",
    [UI_STR_MT_LOC_SANDY_BEACH] = "Песчаный пляж",
    [UI_STR_MT_SLOT_1] = "Слот карты памяти 1",
    [UI_STR_MT_SLOT_2] = "Слот карты памяти 2",
    [UI_STR_MT_OK] = "ОК",
    [UI_STR_MT_BACK] = "Назад",
    [UI_STR_MT_SELECT_SLOT] = "Выберите слот карты памяти.",
    [UI_STR_MT_SELECT_LOAD] = "Выберите файл для загрузки.",
    [UI_STR_MT_NO_SAVE_DATA] = "Нет сохраненных данных.",
    [UI_STR_MT_LOADING] = "Загрузка",
    [UI_STR_MT_SAVE_Q] = "Сохранить?",
    [UI_STR_MT_NO_SPACE] = "На карте памяти (PS2)\nнедостаточно свободного места.",
    [UI_STR_MT_NEED_360] = "(Требуется не менее 360 КБ)",
    [UI_STR_MT_SELECT_SAVE] = "Выберите файл для сохранения.",
    [UI_STR_MT_OVERWRITE] = "Данные в этом файле\nбудут перезаписаны.\nПродолжить?",
    [UI_STR_MT_NOT_FORMATTED] = "Карта памяти (PS2)\nне отформатирована.\nОтформатировать?",
    [UI_STR_MT_FORMATTING] = "Форматирование",
    [UI_STR_MT_SAVING] = "Сохранение",
    [UI_STR_MT_FILE_SAVED] = "Файл сохранен.",
    [UI_STR_MT_RESUME_GAME] = "Продолжить игру",
    [UI_STR_MT_END_GAME] = "Завершить игру",
    [UI_STR_MT_GAME_WILL_END] = "Игра будет завершена.\nПродолжить?",
    [UI_STR_MT_SAVE_FAILED] = "Ошибка сохранения.",
    [UI_STR_MT_FORMAT_FAILED] = "Ошибка форматирования.",
    [UI_STR_MT_LOAD_FAILED] = "Не удалось загрузить данные",
    [UI_STR_MT_NO_ACCESS] = "Нет доступа к\nкарте памяти (PS2)",
    [UI_STR_MT_OPTIONS] = "Настройки",
    [UI_STR_MT_PAUSE_BACK] = "Назад",
    [UI_STR_MT_FILM_EFFECT] = "Эффект пленки",
    [UI_STR_MT_SOUND] = "Звук",
    [UI_STR_MT_STEREO] = "Стерео",
    [UI_STR_MT_MONO] = "Моно",
    [UI_STR_MT_HOLD_TYPE] = "Как держать Йорду",
    [UI_STR_MT_BUTTON_CONFIG] = "Настройки управления",
    [UI_STR_MT_BRIGHTNESS] = "Яркость",
    [UI_STR_MT_PLAYERS] = "Игроки",
    [UI_STR_MT_JUMP] = "Прыжок",
    [UI_STR_MT_ATTACK] = "Атака",
    [UI_STR_MT_ACTION] = "Действие",
    [UI_STR_MT_RELEASE] = "Отпустить",
    [UI_STR_MT_HOLD_HAND_CALL] = "Взять за руку / Позвать",
    [UI_STR_MT_ZOOM] = "Зум",
    [UI_STR_MT_DEFAULT] = "По умолчанию",
    [UI_STR_MT_ADJUST_HINT] = "Настройте кнопками направления",
    [UI_STR_MT_DARK] = "Темнее",
    [UI_STR_MT_LIGHT] = "Светлее",
    [UI_STR_MT_CONTINUE_Q] = "Продолжить?",
    [UI_STR_MT_DIGIT_0] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_1] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_2] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_3] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_4] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_5] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_6] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_7] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_8] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_9] = NULL,   /* English in his table: English */
    [UI_STR_MT_DIGIT_10] = NULL,  /* English in his table: English */
    [UI_STR_MT_COLON] = NULL,     /* English in his table: English */
    [UI_STR_MT_VAL_A] = NULL,     /* English in his table: English */
    [UI_STR_MT_VAL_B] = NULL,     /* English in his table: English */
    [UI_STR_MT_PLAYERS_1] = NULL, /* English in his table: English */
    [UI_STR_MT_PLAYERS_2] = NULL, /* English in his table: English */
    [UI_STR_EXTRAS] = "Дополнительные материалы",
    [UI_STR_EXTRAS_MUSIC] = "Музыка",
    [UI_STR_EXTRAS_MODELS] = "Модели",
    [UI_STR_EXTRAS_CREDITS] = "Авторы",
    [UI_STR_EXTRAS_LOCKED_NOTE] = "Станет доступно после прохождения игры",
    [UI_STR_OPT_MUSIC_VOL] = "Громкость музыки",
    [UI_STR_OPT_EFFECTS_VOL] = "Громкость звуковых эффектов",
    [UI_STR_OPT_VOICE_VOL] = "Громкость голосов",
    [UI_STR_OPT_OUTPUT] = "Вывод звука",
    [UI_STR_VAL_STEREO] = "Стерео",
    [UI_STR_VAL_MONO] = "Моно",
    [UI_STR_OPT_DEVICE] = "Устройство вывода",
    [UI_STR_VAL_DEFAULT_DEVICE] = "По умолчанию",
    [UI_STR_VAL_DEFAULT] = "По умолчанию",
    [UI_STR_GAL_SOUNDTRACK] = "Саундтрек",
    [UI_STR_GAL_SCENE] = "Звуки сцен",
    [UI_STR_GAL_AMBIENCE] = "Окружение",
    [UI_STR_GAL_VOICE] = "Голос",
    [UI_STR_GAL_SE] = "Звуковые эффекты",
    [UI_STR_GAL_PLAYING] = "Воспроизведение",
    [UI_STR_GAL_STOPPED] = "Остановлено",
    [UI_STR_GAL_EMPTY] = "Таблицы звуков игры не загружены",
    [UI_STR_GAL_PAUSED] = "Пауза",
    [UI_STR_HINT_PLAY] = "Воспроизвести",
    [UI_STR_HINT_PAUSE] = "Пауза",
    [UI_STR_HINT_STOP] = "Стоп",
    [UI_STR_HINT_PREV] = "Предыдущий",
    [UI_STR_HINT_NEXT] = "Следующий",
    [UI_STR_HINT_SECTION] = "Раздел",
    [UI_STR_MV_ANIMATION] = "Анимация",
    [UI_STR_MV_LOOP] = "Повтор",
    [UI_STR_MV_FRAME] = "Кадр",
    [UI_STR_MV_NO_ANIMATIONS] = "Нет анимаций",
    [UI_STR_MV_HINT_VIEW] = "Вид",
    [UI_STR_MV_HINT_TITLE] = "Главное меню",
    [UI_STR_MV_HINT_PLAY] = "Воспроизвести",
    [UI_STR_MV_HINT_TURN] = "Правый стик: поворот",
    [UI_STR_MV_HINT_ZOOM] = "Приближение",
    [UI_STR_MV_HINT_MOVE] = "Левый стик: перемещение",
    [UI_STR_MV_HINT_SAVE] = "Select: сохранить файлы моделей",
    [UI_STR_MV_SAVED_FMT] = "Сохранено файлов: %d. Папка: %s",
    [UI_STR_MV_SAVED_NONE] = "Файлы не сохранены",
    [UI_STR_MV_ICO] = "Ико",
    [UI_STR_MV_YORDA] = "Йорда",
    [UI_STR_MV_QUEEN] = "Королева",
    [UI_STR_MV_SHADOW] = "Тень",
    [UI_STR_MV_SHADOW_WINGED] = "Крылатая тень",
    [UI_STR_MV_SHADOW_HORNED] = "Рогатая тень",
    [UI_STR_MV_SHADOW_HORNED_WINGED] = "Крылатая рогатая тень",
    [UI_STR_MV_SHADOW_BULL] = "Тень-бык",
    [UI_STR_MV_SHADOW_BULL_WINGED] = "Крылатая тень-бык",
    [UI_STR_MV_SHADOW_LARVA] = "Тень-личинка",
    [UI_STR_MV_SHADOW_BUTTERFLY] = "Тень-бабочка",
    [UI_STR_MV_SHADOW_SLUG] = "Тень-слизень",
    [UI_STR_MV_SHADOW_BONES] = "Костяная тень",
    [UI_STR_MV_BIRD] = "Птица",
    [UI_STR_MV_GUARD] = "Страж",
    [UI_STR_MV_CAGE] = "Клетка",
    [UI_STR_MV_BOMB] = "Бомба",
    [UI_STR_MV_POT] = "Горшок",
    [UI_STR_MV_BARREL] = "Бочка",
    [UI_STR_MV_LEVER] = "Рычаг",
    [UI_STR_MV_SWORD] = "Меч",
    [UI_STR_MV_MAGIC_SWORD] = "Волшебный меч (меч Королевы)",
    [UI_STR_MV_COUCH] = "Каменная скамья",
    [UI_STR_PHOTO_MODE] = "Фоторежим",
    [UI_STR_PHOTO_FOV] = "Угол обзора %d°",
    [UI_STR_PHOTO_SAVED] = "Снимок сохранен",
    [UI_STR_PHOTO_FAILED] = "Не удалось сохранить снимок",
    [UI_STR_PHOTO_CAM_FREE] = "Свободная камера",
    [UI_STR_PHOTO_CAM_ORBIT] = "Круговая камера",
    [UI_STR_PHOTO_SPEED] = "скорость %s",
    [UI_STR_PHOTO_SPEED_SLOW] = "Медленно",
    [UI_STR_PHOTO_SPEED_NORMAL] = "Обычно",
    [UI_STR_PHOTO_SPEED_FAST] = "Быстро",
    [UI_STR_OPT_BRIGHTNESS] = "Яркость",
    [UI_STR_OPT_HOLD_TYPE] = "Режим держания за руку",
    [UI_STR_OPT_BUTTON_CONFIG] = "Настройка кнопок",
    [UI_STR_OPT_FILM_EFFECT] = "Эффект пленки",
    [UI_STR_OPT_PLAYERS] = "Игроки",
    [UI_STR_OPT_ACH_POPUPS] = "Уведомления о достижениях",
    [UI_STR_VAL_HOLD_A] = "A (удерживать)",
    [UI_STR_VAL_HOLD_B] = "B (переключать)",
    [UI_STR_VAL_HOLD_DISC_A] = "Как на диске (A)",
    [UI_STR_VAL_HOLD_DISC_B] = "Как на диске (B)",
    [UI_STR_HOLD_TYPE_NOTE] =
        "A: удерживайте R1, чтобы держать Йорду за руку. B: нажмите R1, чтобы взять ее за руку, и еще раз, чтобы отпустить.",
    [UI_STR_STICK_FIX_ALSO_NOTE] = "Также находится в разделе «Игровой процесс».",
    [UI_STR_ACH_POPUPS_ALSO_NOTE] = "Также находится в разделе «Достижения».",
    [UI_STR_PLAYERS_NOTE] = "2: второй контроллер управляет Йордой.",
    [UI_STR_BUTTON_CONFIG_NOTE] =
        "Раскладка кнопок игры сохраняется в файле сохранения. Применяется поверх переназначения управления.",
    [UI_STR_OPT_TEXTURE_PACK] = "Пакет текстур",
    [UI_STR_VAL_NONE_INSTALLED] = "Не установлено",
    [UI_STR_TEXTURE_PACK_NOTE] = "Пакеты PCSX2: скопируйте %s в папку textures.",
    [UI_STR_OPT_DUMP_TEXTURES] = "Дамп текстур",
    [UI_STR_DUMP_TEXTURES_NOTE] =
        "Для создателей пакетов: сохраняет текстуры под именами PCSX2 в папку textures/%s/dumps в папке пользователя.",
    [UI_STR_OPT_MODEL_PACK] = "Пакет моделей",
    [UI_STR_MODEL_PACK_NOTE] = "Пакеты моделей: скопируйте %s в папку models.",
    [UI_STR_OPT_DUMP_MODELS] = "Дамп моделей",
    [UI_STR_DUMP_MODELS_NOTE] =
        "Для создателей пакетов: сохраняет части моделей в формате glTF в папку models/%s/dumps в папке пользователя.",
    [UI_STR_OPT_REPORT_PICTURE] = "Сохранить снимок для отчета об ошибке",
    [UI_STR_REPORT_PICTURE_NOTE] =
        "Через 3 секунды сохранит скриншот и лог в ZIP-архив в папку:\n%s",
    [UI_STR_REPORT_PICTURE_ARMED] = "Снимок через 3 секунды",
    [UI_STR_REPORT_PICTURE_ARMED_BODY] = "Выйдите из меню.\nZIP-архив появится в папке:\n%s",
#if ICO_RC_TOOLS
    [UI_STR_OPT_SHARE_REPORT] = NULL,  /* English in his table: English */
    [UI_STR_SHARE_REPORT_NOTE] = NULL, /* English in his table: English */
#endif
    [UI_STR_SECTION_EFFECTS] = "Эффекты",
    [UI_STR_SECTION_PICTURE] = "Изображение",
    [UI_STR_SECTION_DEVELOPER] = "Для разработчиков",
    [UI_STR_OPT_EFFECT_GLOW] = "Свечение",
    [UI_STR_OPT_EFFECT_DEPTH_OF_FIELD] = "Глубина резкости",
    [UI_STR_OPT_EFFECT_SOFTENING] = "Смягчение изображения",
    [UI_STR_OPT_EFFECT_MOTION_BLUR] = "Размытие в движении",
    [UI_STR_OPT_EFFECT_FOG] = "Туман",
    [UI_STR_EFFECTS_NOTE] =
        "Оригинальные эффекты игры. При включении изображение соответствует PS2. Предустановка меняет только межкадровое свечение.",
    [UI_STR_STATS_PLAY_TIME] = "Время игры",
    [UI_STR_STATS_DEATHS] = "Смерти",
    [UI_STR_STATS_CAPTURES] = "Кол-во похизений Йорды",
    [UI_STR_STATS_SAVES] = "Сохранения за это прохождение",
    [UI_STR_STATS_ENEMIES] = "Побежденные враги за это прохождение",
    [UI_STR_STATS_AREA] = "Область",
    [UI_STR_PHOTO_ACT_MOVE] = "движение",
    [UI_STR_PHOTO_ACT_LOOK] = "осмотр",
    [UI_STR_PHOTO_ACT_RISE] = "вверх и вниз",
    [UI_STR_PHOTO_ACT_CIRCLE] = "вращение вокруг",
    [UI_STR_PHOTO_ACT_NEARFAR] = "приближение, отдаление и сдвиг",
    [UI_STR_PHOTO_ACT_ZOOM] = "масштаб",
    [UI_STR_PHOTO_ACT_ROLL] = "наклон",
    [UI_STR_PHOTO_ACT_SWITCH] = "круговая или свободная камера",
    [UI_STR_PHOTO_ACT_SPEED] = "скорость",
    [UI_STR_PHOTO_ACT_RESET] = "сброс",
    [UI_STR_PHOTO_ACT_SAVE] = "сохранить снимок",
    [UI_STR_PHOTO_ACT_HIDE] = "скрыть эту панель (сохраняется)",
    [UI_STR_PHOTO_ACT_BACK] = "назад",
    [UI_STR_PHOTO_ACT_FILM] = "эффект пленки (сохраняется)",
    [UI_STR_PHOTO_FILM_DEJA] = "Дежавю",
    [UI_STR_PHOTO_MOUSE_PREFIX] = "Мышь",
    [UI_STR_PHOTO_UP] = "Вверх",
    [UI_STR_PHOTO_DOWN] = "Вниз",
    [UI_STR_PHOTO_RIGHT] = "Вправо",
    [UI_STR_SECTION_CHARACTERS] = "Настройка персонажей",
    [UI_STR_CHAR_ICO_SKIN] = "Ико: цвет кожи",
    [UI_STR_CHAR_ICO_PONCHO_NAVY] = "Ико: пончо, темно-синее",
    [UI_STR_CHAR_ICO_PONCHO_PINK] = "Ико: пончо, розовое",
    [UI_STR_CHAR_ICO_PONCHO_LIGHT] = "Ико: пончо, светлое",
    [UI_STR_CHAR_ICO_PONCHO_DARK] = "Ико: пончо, темное",
    [UI_STR_CHAR_ICO_TUNIC] = "Ико: туника",
    [UI_STR_CHAR_ICO_SHORTS] = "Ико: шорты",
    [UI_STR_CHAR_YORDA_SKIN] = "Йорда: цвет кожи",
    [UI_STR_CHAR_YORDA_DRESS] = "Йорда: платье",
    [UI_STR_CHAR_RANDOMIZE] = "Случайный выбор",
    [UI_STR_CHAR_RESET] = "Вернуть исходный вид",
    [UI_STR_CHAR_TONE] = "Оттенок %d",
    [UI_STR_CHAR_NOTE_TITLE] = "Цвета сразу применяются в игре.",
    [UI_STR_CHAR_NOTE_PAUSE] = "Цвета в этим меню меняются по мере выбора.",
    [UI_STR_CHAR_NOTE_PACK] =
        "Пакет текстур применен. Если в нем присутствуют текстуры Ико и Йорды, они заменят выбранные цвета.",
    [UI_STR_COLOUR_RED] = "Красный",
    [UI_STR_COLOUR_CRIMSON] = "Багровый",
    [UI_STR_COLOUR_ROSE] = "Розовый",
    [UI_STR_COLOUR_PINK] = "Розовый",
    [UI_STR_COLOUR_MAGENTA] = "Пурпурно-розовый",
    [UI_STR_COLOUR_PLUM] = "Сливовый",
    [UI_STR_COLOUR_VIOLET] = "Фиолетовый",
    [UI_STR_COLOUR_INDIGO] = "Индиго",
    [UI_STR_COLOUR_NAVY] = "Темно-синий",
    [UI_STR_COLOUR_BLUE] = "Синий",
    [UI_STR_COLOUR_SKY] = "Голубой",
    [UI_STR_COLOUR_TEAL] = "Бирюзовый",
    [UI_STR_COLOUR_CYAN] = "Циановый",
    [UI_STR_COLOUR_GREEN] = "Зеленый",
    [UI_STR_COLOUR_MOSS] = "Зеленый мох",
    [UI_STR_COLOUR_OLIVE] = "Оливковый",
    [UI_STR_COLOUR_GOLD] = "Золотой",
    [UI_STR_COLOUR_ORANGE] = "Оранжевый",
    [UI_STR_COLOUR_RUST] = "Ржавый",
    [UI_STR_COLOUR_BROWN] = "Коричневый",
    [UI_STR_COLOUR_SAND] = "Песочный",
    [UI_STR_COLOUR_WHITE] = "Белый",
    [UI_STR_COLOUR_GREY] = "Серый",
    [UI_STR_COLOUR_BLACK] = "Черный",
    [UI_STR_CHAR_SWITCH_YORDA] = "Переключиться на Йорду",
    [UI_STR_CHAR_SWITCH_ICO] = "Переключиться на Ико",
    [UI_STR_CHAR_HINT_COLOUR] = "Цвет",
    [UI_STR_CHAR_HINT_CHARACTER] = "Персонаж",
    [UI_STR_OPT_WINDOW_MODE] = "Режим окна",
    [UI_STR_VAL_WINDOWED] = "В окне",
    [UI_STR_VAL_BORDERLESS] = "Без рамки",
    [UI_STR_OPT_EFFECT_CINEMATIC_BARS] = "Кинематографические полосы",
    [UI_STR_OPT_FULL_PIXEL] = "Полный пиксель (точные пиксели экрана)",
    [UI_STR_SECTION_GRAPHICS] = "Графика",
    [UI_STR_OPT_GRAPHICS_API] = "Графический API",
    [UI_STR_VAL_GRAPHICS_AUTOMATIC] = "Автоматически",
    [UI_STR_GRAPHICS_API_NOTE] =
        "Применить» переключает API сейчас. Иначе настройка вступит в силу при следующем запуске.",
    [UI_STR_OPT_GRAPHICS_ADAPTER] = NULL,    /* English in his table: English */
    [UI_STR_GRAPHICS_ADAPTER_NOTE] = NULL,   /* English in his table: English */
    [UI_STR_GRAPHICS_ADAPTER_FAILED] = NULL, /* English in his table: English */
    [UI_STR_GRAPHICS_APPLY] = "Применить",
    [UI_STR_GRAPHICS_APPLY_NOTE] =
        "Переключает API без выхода из игры. Короткая пауза — это нормально.",
    [UI_STR_GRAPHICS_KEEP_ASK] = "Сохранить эти настройки? Отмена через %d с",
    [UI_STR_GRAPHICS_KEEP] = "Сохранить",
    [UI_STR_GRAPHICS_REVERT] = "Отменить",
    [UI_STR_GRAPHICS_FAILED] = "Не удалось запустить рендерер %s; останется %s",
    [UI_STR_SECTION_GPU_DRIVER] = "Графический драйвер",
    [UI_STR_OPT_GPU_DRIVER] = "Драйвер",
    [UI_STR_VAL_GPU_BUILTIN] = "Встроенный",
    [UI_STR_GPU_DRIVER_ADD] = "Добавить драйвер",
    [UI_STR_GPU_DRIVER_REMOVE] = "Удалить этот драйвер",
    [UI_STR_GPU_DRIVER_NOTE] =
        "Только для графики Adreno. Будет использоваться при следующем запуске.",
    [UI_STR_GPU_DRIVER_ADDED] = "Драйвер добавлен",
    [UI_STR_GPU_DRIVER_BAD] = "Этот файл не является пакетом драйвера.",
    [UI_STR_GPU_DRIVER_REMOVED] = "Драйвер удален",
    [UI_STR_GPU_DRIVER_FAILED] =
        "Выбранный драйвер не запустился при прошлом запуске. Используется встроенный драйвер телефона.",
    [UI_STR_GPU_DRIVER_NOSPACE] = "Недостаточно места для добавления драйвера.",
    [UI_STR_GPU_DRIVER_NO_PICKER] =
        "Не удалось открыть окно выбора файла. Скопируйте ZIP-файл драйвера в папку drivers игры вручную: %s",
    [UI_STR_GPU_DRIVER_NO_PICKER_APP] =
        "На устройстве нет приложения для выбора файлов. Скопируйте ZIP-файл драйвера в папку drivers игры вручную: %s",
    [UI_STR_GPU_DRIVER_UNREADABLE] =
        "Не удалось прочитать выбранный файл. Сначала скопируйте его на устройство, затем выберите снова.",
    [UI_STR_GPU_DRIVER_ADD_FILE] = "Добавить из папки drivers",
    [UI_STR_GPU_DRIVER_CANCELLED] =
        "Файл не выбран. Если окно выбора файлов не открывается, скопируйте ZIP-файл драйвера в папку drivers игры и выберите «Добавить из папки drivers»: %s",
    [UI_STR_GPU_DRIVER_NOTE_LOST] =
        NULL, /* longer than its space (373 bytes): English until shortened */
    [UI_STR_QUIT_GAME] = "Выйти из игры",
    [UI_STR_QUIT_GAME_CONFIRM] = "Хотите выйти из игры?",
    [UI_STR_OPT_MOUSE_SPEED] = "Скорость камеры мышью",
    [UI_STR_OPT_MOUSE_RANGE] = "Диапазон движения камеры мышью",
    [UI_STR_OPT_MOUSE_RETURN] = "Автовозврат камеры",
    [UI_STR_VAL_RANGE_NORMAL] = "Обычная",
    [UI_STR_VAL_RANGE_FULL] = "Полная",
    [UI_STR_VAL_INSTANT] = "Мгновенная",
    [UI_STR_OPT_DOOR_FIX] = "Исправление двери Восточного отражателя",
    [UI_STR_OPT_DOOR_FIX_NOTE] =
        "Исправляет ошибку Восточного отражателя: Ико и Йорду больше не выбрасывает наружу после загрузки, если они держатся за руки.",
    [UI_STR_OPT_YORDA_TRIPS] = NULL,      /* newer than his table: English */
    [UI_STR_OPT_YORDA_TRIPS_NOTE] = NULL, /* newer than his table: English */
    [UI_STR_OPT_NATURAL_CHAINS] = "Реалистичные цепи",
    [UI_STR_OPT_NATURAL_CHAINS_NOTE] =
        "Опускающаяся для Ико цепь сохраняет правильный размер звеньев по всей длине.",
    [UI_STR_OPT_SKIP_OPENING] = "Пропустить вступление",
    [UI_STR_OPT_SKIP_OPENING_NOTE] =
        "Игра запускается с главного меню, без логотипа Sony и вступительной сцены. Изменение вступит в силу при следующем запуске.",
    [UI_STR_OPT_SECOND_CARD] = NULL,           /* newer than his table: English */
    [UI_STR_OPT_SECOND_CARD_NOTE] = NULL,      /* newer than his table: English */
    [UI_STR_OPT_SHADOWS_TOGETHER] = NULL,      /* newer than his table: English */
    [UI_STR_OPT_SHADOWS_TOGETHER_NOTE] = NULL, /* newer than his table: English */
    [UI_STR_OPT_AA] = "Сглаживание",
    [UI_STR_OPT_AA_NOTE] =
        "Сглаживает зубчатые края. Суперсэмплинг увеличивает число пикселей в 4 (2x) или 16 (4x) раз. При падении FPS до 30 снизьте значение.",
    [UI_STR_OPT_DOWNSAMPLE] = "Понижение разрешения",
    [UI_STR_VAL_DOWNSAMPLE_BOX] = "До исходного",
    [UI_STR_OPT_DOWNSAMPLE_NOTE] =
        "Рендерит в указанном разрешении и уменьшает до исходного. Требует масштаб от 2x. Не работает с ЭЛТ-фильтром и в окне.",
    [UI_STR_AA_OFF] = "Выкл.",
    [UI_STR_AA_SSAA2] = "Суперсэмплинг 2x",
    [UI_STR_AA_SSAA4] = "Суперсэмплинг 4x",
    [UI_STR_AA_MSAA2] = NULL, /* English in his table: English */
    [UI_STR_AA_MSAA4] = NULL, /* English in his table: English */
    [UI_STR_AA_MSAA8] = NULL, /* English in his table: English */
    [UI_STR_AA_UNAVAILABLE] = " (выкл.: недоступно)",
    [UI_STR_EXTRAS_STEAM] = "Добавить в Steam",
    [UI_STR_STEAM_ADDED] = "Добавлено в Steam",
    [UI_STR_STEAM_ADDED_BODY] = "Запустите Steam и найдите ICO\nв вашей библиотеке.",
    [UI_STR_STEAM_EXISTS] = "Уже добавлено в вашу библиотеку Steam",
    [UI_STR_STEAM_RUNNING] = "Сначала закройте Steam",
    [UI_STR_STEAM_RUNNING_BODY] =
        "Затем попробуйте снова. На Steam Deck\nпереключитесь в режим рабочего стола.",
    [UI_STR_STEAM_NOT_FOUND] = "Steam не найден",
    [UI_STR_STEAM_NOT_FOUND_BODY] = "Сначала установите Steam.",
    [UI_STR_STEAM_NO_USER] = "Аккаунт Steam не найден",
    [UI_STR_STEAM_NO_USER_BODY] = "Войдите в Steam,\nзатем попробуйте снова.",
    [UI_STR_STEAM_FAILED] = "Не удалось добавить в Steam",
    [UI_STR_STEAM_FAILED_BODY] =
        "Не удалось изменить список ярлыков.\nВ README описано, как добавить игру вручную.",
    [UI_STR_EXTRAS_EXPORT_TEXTURES] = "Экспортировать текстуры",
    [UI_STR_EXPORT_TEXTURES_STOP] = "Остановить экспорт",
    [UI_STR_EXPORT_TEXTURES_NOTE] =
        "Для создателей пакетов: сохраняет все изображения с диска в папку textures игры, используя имена PCSX2.",
    [UI_STR_EXPORT_TEXTURES_PROGRESS] = "Экспорт текстур: %d из %d",
    [UI_STR_EXPORT_TEXTURES_DONE] = "Текстуры экспортированы",
    [UI_STR_EXPORT_TEXTURES_DONE_BODY] = "Сохранено изображений: %d\nПапка: %s",
    [UI_STR_EXPORT_TEXTURES_STOPPED] = "Экспорт остановлен",
    [UI_STR_EXPORT_TEXTURES_STOPPED_BODY] = "Остановлено после экспорта %d изображений",
    [UI_STR_EXPORT_TEXTURES_FAILED] = "Не удалось экспортировать текстуры",
    [UI_STR_EXPORT_TEXTURES_FAILED_BODY] = "Не удалось записать данные\nв папку %s",
    [UI_STR_EXTRAS_BACKUP] = NULL,         /* newer than his table: English */
    [UI_STR_EXTRAS_RESTORE] = NULL,        /* newer than his table: English */
    [UI_STR_BACKUP_NOTE] = NULL,           /* newer than his table: English */
    [UI_STR_RESTORE_NOTE] = NULL,          /* newer than his table: English */
    [UI_STR_BACKUP_CHOOSING] = NULL,       /* newer than his table: English */
    [UI_STR_BACKUP_PROGRESS] = NULL,       /* newer than his table: English */
    [UI_STR_RESTORE_AGAIN] = NULL,         /* newer than his table: English */
    [UI_STR_RESTORE_CONFIRM_TITLE] = NULL, /* newer than his table: English */
    [UI_STR_RESTORE_CONFIRM_BODY] = NULL,  /* newer than his table: English */
    [UI_STR_RESTORE_CHOOSING] = NULL,      /* newer than his table: English */
    [UI_STR_RESTORE_READING] = NULL,       /* newer than his table: English */
    [UI_STR_RESTORE_PROGRESS] = NULL,      /* newer than his table: English */
    [UI_STR_RESTORE_THIS] = NULL,          /* newer than his table: English */
    [UI_STR_RESTORE_ASK_NOTE] = NULL,      /* newer than his table: English */
    [UI_STR_RESTORE_ASK_TITLE] = NULL,     /* newer than his table: English */
    [UI_STR_RESTORE_VERSION] = NULL,       /* newer than his table: English */
    [UI_STR_RESTORE_SAVED] = NULL,         /* newer than his table: English */
    [UI_STR_RESTORE_DISCS] = NULL,         /* newer than his table: English */
    [UI_STR_RESTORE_OTHER_DISC] = NULL,    /* newer than his table: English */
    [UI_STR_RESTORE_PRESS] = NULL,         /* newer than his table: English */
    [UI_STR_BACKUP_DONE] = NULL,           /* newer than his table: English */
    [UI_STR_BACKUP_DONE_BODY] = NULL,      /* newer than his table: English */
    [UI_STR_BACKUP_FAILED] = NULL,         /* newer than his table: English */
    [UI_STR_RESTORE_DONE] = NULL,          /* newer than his table: English */
    [UI_STR_RESTORE_DONE_RESTART] = NULL,  /* newer than his table: English */
    [UI_STR_RESTORE_DONE_CLOSE] = NULL,    /* newer than his table: English */
    [UI_STR_RESTORE_FAILED] = NULL,        /* newer than his table: English */
    [UI_STR_BACKUP_WHY_BUSY] = NULL,       /* newer than his table: English */
    [UI_STR_BACKUP_WHY_NOTHING] = NULL,    /* newer than his table: English */
    [UI_STR_BACKUP_WHY_WRITE] = NULL,      /* newer than his table: English */
    [UI_STR_BACKUP_WHY_READ] = NULL,       /* newer than his table: English */
    [UI_STR_BACKUP_WHY_NOT_BACKUP] = NULL, /* newer than his table: English */
    [UI_STR_BACKUP_WHY_NEWER] = NULL,      /* newer than his table: English */
    [UI_STR_BACKUP_WHY_DAMAGED] = NULL,    /* newer than his table: English */
    [UI_STR_BACKUP_WHY_UNSAFE] = NULL,     /* newer than his table: English */
    [UI_STR_BACKUP_WHY_TOO_BIG] = NULL,    /* newer than his table: English */
    [UI_STR_BACKUP_WHY_NO_DIALOG] = NULL,  /* newer than his table: English */
    [UI_STR_BACKUP_WHY_NO_SPACE] = NULL,   /* newer than his table: English */
    [UI_STR_VAL_SMOOTH] = "Плавно",
    [UI_STR_OPT_SHOW_FPS] = "Счетчик кадров",
    [UI_STR_EFFECT_MOTION_BLUR_NOTE] =
        "«Оригинал» обновляет шлейф с кадрами игры. «Плавно» — с каждым отображаемым кадром, сохраняя длину шлейфа.",
    [UI_STR_LANG_KO] = NULL, /* every table names a language in its own words: English */
    [UI_STR_LANG_ZH] = NULL, /* every table names a language in its own words: English */
    [UI_STR_SECTION_TOUCH] = "Сенсорный экран",
    [UI_STR_OPT_TOUCH_EDIT] = "Изменить расположение",
    [UI_STR_OPT_TOUCH_SNAP] = "Привязка к сетке",
    [UI_STR_OPT_TOUCH_GRID] = "Размер сетки",
    [UI_STR_VAL_MM] = "%d мм",
    [UI_STR_TOUCH_RESET] = "Сбросить расположение",
    [UI_STR_TOUCH_RESET_ALL] = "Сбросить все расположения",
    [UI_STR_TOUCH_EDIT_NOTE] =
        "Перемещайте и меняйте размер экранных кнопок. Нажмите «Готово», чтобы сохранить.",
    [UI_STR_TOUCH_EDIT_LOCKED] =
        "Включите сенсорное управление, чтобы изменить расположение кнопок.",
    [UI_STR_TED_DONE] = "Готово",
    [UI_STR_TED_UNDO] = "Отменить",
    [UI_STR_TED_RESET] = "Сбросить",
    [UI_STR_TED_SNAP] = "Привязка",
    [UI_STR_TED_GRID] = "Сетка",
    [UI_STR_TED_SIZE] = "Размер",
    [UI_STR_TED_OPACITY] = "Непрозрачность",
    [UI_STR_TED_ALL] = "Все",
    [UI_STR_TED_THIS_SCREEN] = "Этот экран",
    [UI_STR_TED_ALL_SCREENS] = "Все экраны",
    [UI_STR_TED_CANCEL] = "Отмена",
    [UI_STR_TED_HIDDEN] = "Скрыто",
    [UI_STR_TED_OFF] = "Выкл.",
    [UI_STR_TED_STICK] = "Стик",
    [UI_STR_TED_LOOK] = "Панель обзора",
    [UI_STR_TED_HINT] =
        "Нажмите для выбора, перетащите для перемещения, сожмите/растяните для изменения размера.",
    [UI_STR_TED_OVERLAP] = "При наложении кнопок приоритет у той, которая создана первой.",
    [UI_STR_TED_COVERED] = "Кнопка не может перекрывать центральную часть другой кнопки.",
    [UI_STR_ISO_NEED_SPACE] =
        "Для образ диска требуется %llu.%llu ГБ свободного места в %s; сейчас свободно %llu.%llu ГБ.\nОсвободите место и запустите игру снова.",
    [UI_STR_ISO_COPY_FAILED] =
        "Не удалось скопировать образ диска в %s.\nУбедитесь, что свободно около %llu.%llu ГБ и файл все еще доступен, затем запустите игру снова. Подробности смотрите в журнале.",
    [UI_STR_SECTION_CHAINS] = NULL,    /* newer than his table: English */
    [UI_STR_SECTION_SHADOWS] = NULL,   /* newer than his table: English */
    [UI_STR_SECTION_CUTSCENES] = NULL, /* newer than his table: English */
    [UI_STR_OPT_VAR_TOUGHNESS] = "Прочность теней",
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE] =
        "Стойкость теней как в версии NTSC. В следующих прохождениях сложность не растет.",
    [UI_STR_VAL_VAR_AMERICAN] = "Американская",
    [UI_STR_VAL_VAR_NOT_TOUGHER] = "Без усиления в следующих прохождениях",
    [UI_STR_OPT_VAR_ONE_HIT] = "Одно попадание за взмах",
    [UI_STR_OPT_VAR_ONE_HIT_NOTE] = "Каждый взмах оружия Ико наносит тени урон только один раз.",
    [UI_STR_OPT_VAR_NEVER_DODGE] = "Тени не уклоняются",
    [UI_STR_OPT_VAR_NEVER_DODGE_NOTE] = "Тени не будут уклоняться от ударов Ико.",
    [UI_STR_OPT_VAR_AGGRESSION] = "Агрессивность теней",
    [UI_STR_VAL_VAR_AGG_OWN] = "Оригинал",
    [UI_STR_VAL_VAR_AGG_BOLD_PATIENT] = "Смелые, неторопливые",
    [UI_STR_VAL_VAR_AGG_BOLD_QUICK] = "Смелые, быстрые",
    [UI_STR_VAL_VAR_AGG_WARY_PATIENT] = "Осторожные, неторопливые",
    [UI_STR_VAL_VAR_AGG_WARY_QUICK] = "Осторожные, быстрые",
    [UI_STR_OPT_VAR_AGGRESSION_NOTE] =
        "Стиль боя теней. Вариант «Как задумано» сохраняет исходное поведение.",
    [UI_STR_OPT_VAR_NO_HINTS] = "Без подсказок",
    [UI_STR_OPT_VAR_NO_HINTS_NOTE] =
        "Йорда не подсказывает, куда идти, как на североамериканском диске.",
    [UI_STR_OPT_VAR_BARRIER] = "Барьер Королевы",
    [UI_STR_VAL_VAR_HITS_5] = "5 ударов",
    [UI_STR_VAL_VAR_HITS_7] = "7 ударов",
    [UI_STR_OPT_VAR_BARRIER_NOTE] = "Сколько ударов требуется, чтобы разрушить барьер Королевы.",
    [UI_STR_OPT_VAR_NO_LOOK] = "Отключить обзор во время кат-сцен",
    [UI_STR_OPT_VAR_NO_LOOK_NOTE] =
        "Правый стик больше не управляет обзором во время кат-сцен. Достижения не отключаются.",
    [UI_STR_OPT_VAR_IGNORE_CAMS] = "Игнорировать камеру во время кат-сцен",
    [UI_STR_OPT_VAR_IGNORE_CAMS_NOTE] =
        "Кат-сцены могут отображаться некорректно: игра может показывать места, которые не предназначались для просмотра. Отключает достижения.",
    [UI_STR_OPT_VAR_DEBUG_MENU] = "Меню отладки",
    [UI_STR_OPT_VAR_DEBUG_MENU_NOTE] = "Встроенное меню отладки игры. Отключает достижения.",
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE_DEMO] =
        NULL, /* longer than its space (422 bytes): English until shortened */
    [UI_STR_OPT_VAR_NO_HINTS_NOTE_2001] =
        "В этой версии игры подсказок нет, эта настройка ничего не меняет.",
    [UI_STR_OPT_VAR_NO_LOOK_NOTE_2001] =
        "В этой версии игры нельзя осматриваться во время роликов, поэтому эта настройка ничего не меняет. Достижения не отключаются.",
    [UI_STR_GPU_HANG_TURNIP] =
        "При ошибках на встроенном драйвере Qualcomm этого устройства может помочь пакет драйверов Turnip: добавьте его в «Настройки > Графический драйвер > Добавить драйвер». Он будет использоваться при следующем запуске.",
    [UI_STR_STATES] = "Сохранить состояние",
    [UI_STR_STATES_SLOT] = "Слот %d",
    [UI_STR_STATES_EMPTY] = "Пусто",
    [UI_STR_STATES_ACT_SAVE] = "Сохранить",
    [UI_STR_STATES_ACT_LOAD] = "Загрузить",
    [UI_STR_STATES_ACT_DELETE] = "Удалить",
    [UI_STR_STATES_CONFIRM] = "Нажмите еще раз, чтобы %s",
    [UI_STR_STATES_SAVED] = "Состояние сохранено в слот %d",
    [UI_STR_STATES_LOADED] = "Состояние загружено из слота %d",
    [UI_STR_STATES_DELETED] = "Слот %d очищен",
    [UI_STR_STATES_NOTE] = NULL, /* English changed since his table */
    [UI_STR_STATES_PAUSE_FIRST] = "Приостановите игру, чтобы сохранить состояние",
    [UI_STR_STATES_REFUSED_BUILD] = "Сохранено в другой версии игры",
    [UI_STR_STATES_REFUSED_DISC] = "Сохранено с другого диска",
    [UI_STR_STATES_REFUSED_BUSY] = "Подождите, идет процесс загрузки или сохранения",
    [UI_STR_STATES_REFUSED_CHECK] = "Не удалось восстановить состояние",
    [UI_STR_STATES_OFF] = "В этой сборке сохранение состояний отключено",
    [UI_STR_STATES_TITLE_HINT] = "Сохранение выполняется в меню паузы",
    [UI_STR_STATES_SAVE_FAILED] = "Не удалось сохранить состояние",
    [UI_STR_STATES_XB_OLD] = NULL,    /* newer than his table: English */
    [UI_STR_STATES_XB_CODE] = NULL,   /* newer than his table: English */
    [UI_STR_STATES_XB_DATA] = NULL,   /* newer than his table: English */
    [UI_STR_STATES_XB_PINNED] = NULL, /* newer than his table: English */
    [UI_STR_OPT_EFFECT_GLOW_SMOOTH] = "Свечение между кадрами",
    [UI_STR_EFFECT_GLOW_SMOOTH_NOTE] =
        "«Оригинал» сохраняет свечение, создаваемое игрой. «Плавно» пересчитывает его для каждого кадра, повышая нагрузку на GPU.",
    [UI_STR_EFFECT_GLOW_SMOOTH_LOCKED] =
        "Работает только при частоте кадров выше «Оригинальной» и включенном свечении.",
    [UI_STR_OPT_EFFECT_MOTION_BLUR_STRENGTH] = NULL,  /* newer than the translation: English */
    [UI_STR_EFFECT_MOTION_BLUR_STRENGTH_NOTE] = NULL, /* newer than the translation: English */
    [UI_STR_SECTION_UNUSED] = NULL,                   /* newer than his table: English */
    [UI_STR_UNUSED_ARENA] = NULL,                     /* newer than his table: English */
    [UI_STR_UNUSED_ARENA_NOTE] = NULL,                /* newer than his table: English */
    [UI_STR_UNUSED_CLIMB] = NULL,                     /* newer than his table: English */
    [UI_STR_UNUSED_CLIMB_NOTE] = NULL,                /* newer than his table: English */
    [UI_STR_UNUSED_MOVIE] = NULL,                     /* newer than his table: English */
    [UI_STR_UNUSED_MOVIE_NOTE] = NULL,                /* newer than his table: English */
    [UI_STR_UNUSED_ART] = NULL,                       /* newer than his table: English */
    [UI_STR_UNUSED_ART_NOTE] = NULL,                  /* newer than his table: English */
    [UI_STR_UNUSED_ART_VER] = NULL,                   /* newer than his table: English */
    [UI_STR_UNUSED_ART_START] = NULL,                 /* newer than his table: English */
    [UI_STR_UNUSED_ART_COPYRIGHT] = NULL,             /* newer than his table: English */
    [UI_STR_STATES_REFUSED_UNUSED] = NULL,            /* newer than his table: English */
    [UI_STR_LANG_RU_BOBTTZ] = "Русский (bob-ttz)",
    [UI_STR_LANG_RU_COBRA838] = "Русский (cobra838)",
    [UI_STR_LANG_PT_BR] = "Português (Brasil) (ichagas7)",
    /* ---- new since v0.10.2: English until translated ---- */
    /* Written by the maintainer, please check: UI_STR_NEWGAME_START, UI_STR_NEWGAME_START_SCREEN (above). */
    [UI_STR_VAL_ALWAYS_SCENES] = NULL,         /* "Always, Start only in scenes" */
    [UI_STR_OPT_UPSCALE] = NULL,               /* "Upscaling" */
    [UI_STR_VAL_UPSCALE_FSR1] = NULL,          /* "FSR 1.0" */
    [UI_STR_VAL_UPSCALE_FSR3] = NULL,          /* "FSR 3.1" */
    [UI_STR_OPT_UPSCALE_QUALITY] = NULL,       /* "Upscaling quality" */
    [UI_STR_VAL_UPSCALE_Q_NATIVE] = NULL,      /* "Native AA" */
    [UI_STR_VAL_UPSCALE_Q_QUALITY] = NULL,     /* "Quality" */
    [UI_STR_VAL_UPSCALE_Q_BALANCED] = NULL,    /* "Balanced" */
    [UI_STR_VAL_UPSCALE_Q_PERFORMANCE] = NULL, /* "Performance" */
    [UI_STR_OPT_UPSCALE_SHARPNESS] = NULL,     /* "Sharpness" */
    /* "FSR (AMD) sharpens a picture drawn smaller than the screen. Not with the CRT filter or at Window. 3.1: no Downsampling; anti-aliasing off." */
    [UI_STR_OPT_UPSCALE_NOTE] = NULL,
    [UI_STR_AA_FSR3] = NULL,            /* " (off: FSR 3.1)" */
    [UI_STR_EXTRAS_DESKTOP] = NULL,     /* "Add to the applications menu" */
    [UI_STR_DESKTOP_ADDED] = NULL,      /* "Added to the menu" */
    [UI_STR_DESKTOP_ADDED_BODY] = NULL, /* "The game is in your\napplications menu." */
    [UI_STR_DESKTOP_FAILED] = NULL,     /* "Could not add to the menu" */
    /* "The menu entry could not be\nwritten to your user folder." */
    [UI_STR_DESKTOP_FAILED_BODY] = NULL,
    [UI_STR_SECTION_COMBAT] = NULL,     /* "Combat" */
    [UI_STR_OPT_VAR_AUTO_GUARD] = NULL, /* "Automatic guard" */
    /* "Off: Ico no longer blocks a Shadow’s attack from the front; it lands as an attack from behind does." */
    [UI_STR_OPT_VAR_AUTO_GUARD_NOTE] = NULL,
    [UI_STR_OPT_VAR_ATTACK_TURN] = NULL, /* "Turn to face shadows" */
    /* "Off: Ico swings straight ahead instead of turning toward the nearest Shadow; the swing’s reach is unchanged." */
    [UI_STR_OPT_VAR_ATTACK_TURN_NOTE] = NULL,
    [UI_STR_OPT_VAR_SHADOWS_WAIT_DOWN] = NULL, /* "Shadows wait while Ico is down" */
    /* "Off: the Shadows no longer hold back while Ico is knocked down, and their swings land while he is on the ground and getting up." */
    [UI_STR_OPT_VAR_SHADOWS_WAIT_DOWN_NOTE] = NULL,
    [UI_STR_OPT_VAR_SWORD_COLOUR] = NULL, /* "Light sword colour" */
    /* "Red: the light sword leaves a red trail, as its unused twin in the game does; nothing else changes. From the next room." */
    [UI_STR_OPT_VAR_SWORD_COLOUR_NOTE] = NULL,
    [UI_STR_OPT_VAR_WEAPON] = NULL, /* "Stick" */
    /* "Insect net: each stick is the game’s unused insect net; it cannot be swung or lit and never hurts a Shadow. From the next room." */
    [UI_STR_OPT_VAR_WEAPON_NOTE] = NULL,
    [UI_STR_VAL_VAR_INSECT_NET] = NULL,    /* "Insect net" */
    [UI_STR_VAL_VAR_THIRD_JOURNEY] = NULL, /* "Third journey" */
    /* "Shadows as tough as on a third playthrough, which the game never reaches (twice the first journey’s)." */
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE_THIRD] = NULL,
    [UI_STR_OPT_VAR_PEACEFUL] = NULL, /* "Peaceful shadows" */
    /* "On: Shadows stay where they appear and never go after Ico or Yorda." */
    [UI_STR_OPT_VAR_PEACEFUL_NOTE] = NULL,
    [UI_STR_OPT_VAR_CHAIN_SPEED] = NULL, /* "Chain swing speed" */
    /* "How fast a chain swings when Ico hangs on it and swings it. 1 is the slowest, 10 the fastest, 4 the game’s own. Achievements stay on." */
    [UI_STR_OPT_VAR_CHAIN_SPEED_NOTE] = NULL,
    [UI_STR_OPT_VAR_CHAIN_DAMPING] = NULL, /* "Chain swing slowdown" */
    /* "How quickly a swing dies down while Ico is not swinging the chain. 1 is the slowest, 10 the quickest, 4 the game’s own. Achievements stay on." */
    [UI_STR_OPT_VAR_CHAIN_DAMPING_NOTE] = NULL,
    [UI_STR_VAL_VAR_CHAIN_ORIGINAL] = NULL, /* "4 (original)" */
    [UI_STR_OPT_FREE_MOVEMENT] = NULL,      /* "Free movement" */
    /* "Press L2 to fly Ico with the sticks, L3 to set him down. While on, it takes L3: Look at Yorda waits until you turn it off. Switches achievements off." */
    [UI_STR_OPT_FREE_MOVEMENT_NOTE] = NULL,
    [UI_STR_REMAP_ASK_HINT] = NULL, /* "Ask Yorda for a hint" */
    /* ---- new since v0.11.2: English until translated ---- */
    [UI_STR_DIFF] = NULL, /* "Difficulty" */
    /* "Sets the Shadows, the rescue time and the rules for this new journey. The save keeps the choice." */
    [UI_STR_DIFF_NOTE] = NULL,
    [UI_STR_DIFF_EASY] = NULL,   /* "Easy" */
    [UI_STR_DIFF_NORMAL] = NULL, /* "Normal" */
    [UI_STR_DIFF_HARD] = NULL,   /* "Hard" */
    [UI_STR_DIFF_CUSTOM] = NULL, /* "Custom" */
    /* "Slower, gentler Shadows that never take Yorda and never dodge, and more time to rescue her." */
    [UI_STR_DIFF_EASY_NOTE] = NULL,
    [UI_STR_DIFF_NORMAL_NOTE] = NULL, /* "The game as it shipped." */
    /* "Faster, tougher Shadows that attack together, no automatic guard, less time to rescue Yorda, game over after 3 knock-downs in a room." */
    [UI_STR_DIFF_HARD_NOTE] = NULL,
    [UI_STR_DIFF_CUSTOM_NOTE] = NULL, /* "Your own rules. Change every row under Customize." */
    [UI_STR_DIFF_CUSTOMIZE] = NULL,   /* "Customize" */
    /* "Change each rule on its own. A mix that matches no preset shows as Custom." */
    [UI_STR_DIFF_CUSTOMIZE_NOTE] = NULL,
    [UI_STR_DIFF_RULES] = NULL,      /* "Rules" */
    [UI_STR_DIFF_NO_SHADOWS] = NULL, /* "No Shadows" */
    /* "On: Shadows never appear. Some story moments are lost or play differently without them." */
    [UI_STR_DIFF_NO_SHADOWS_NOTE] = NULL,
    [UI_STR_DIFF_KNOCK_LIMIT] = NULL, /* "Knock-down limit" */
    /* "A game over once Ico has been knocked down this many times. Off sets no limit." */
    [UI_STR_DIFF_KNOCK_LIMIT_NOTE] = NULL,
    [UI_STR_DIFF_KNOCK_SCOPE] = NULL, /* "Knock-downs count" */
    /* "Counts knock-downs in each room (starting again on entering one) or across the whole journey. Does nothing while the limit is Off." */
    [UI_STR_DIFF_KNOCK_SCOPE_NOTE] = NULL,
    [UI_STR_DIFF_SCOPE_ROOM] = NULL,    /* "Each room" */
    [UI_STR_DIFF_SCOPE_JOURNEY] = NULL, /* "Whole journey" */
    [UI_STR_DIFF_PERMADEATH] = NULL,    /* "Permadeath" */
    /* "On: any game over ends this journey. There is no Continue, and the save can no longer be loaded." */
    [UI_STR_DIFF_PERMADEATH_NOTE] = NULL,
    [UI_STR_DIFF_LOCKED_NOTE] = NULL, /* "Chosen when the journey began" */
    [UI_STR_DIFF_LINE] = NULL,        /* "Difficulty" */
    [UI_STR_DIFF_LINK] = NULL,        /* "Difficulty" */
    [UI_STR_DIFF_TOAST_ENDED] = NULL, /* "This journey has ended." */
    /* "Save states cannot be loaded on a Permadeath journey." */
    [UI_STR_DIFF_STATES_LOCKED] = NULL,
    [UI_STR_DIFF_WORD_PERMADEATH] = NULL, /* "Permadeath" */
    /* "Save states cannot be made on a Permadeath journey." */
    [UI_STR_DIFF_STATES_SAVE_LOCKED] = NULL,
    /* ---- new since v0.11.8: English until translated ---- */
    [UI_STR_STATES_CKPT_ROW] = NULL, /* "Loads from its last checkpoint" */
    /* "Resumed at its last checkpoint\n(made by version %s)." */
    [UI_STR_STATES_CKPT_LOADED] = NULL,
    /* "Made by version %s: it cannot be\nresumed and has no checkpoint." */
    [UI_STR_STATES_CKPT_NONE] = NULL,
    [UI_STR_STATES_PAUSE_FIRST_LOAD] = NULL, /* "Pause the game to load this state" */
    /* ---- new since v0.11.12: English until translated ---- */
    [UI_STR_OPT_BUTTON_PICTURES] = NULL, /* "Button pictures" */
    /* "The buttons shown in menus and photo mode. Auto follows the controller you used last." */
    [UI_STR_BUTTON_PICTURES_NOTE] = NULL,
    /* ---- new since v0.11.14: English until translated ---- */
    [UI_STR_OPT_ZOOM_TYPE] = NULL,   /* "Zoom type" */
    [UI_STR_VAL_ZOOM_HOLD] = NULL,   /* "Hold" */
    [UI_STR_VAL_ZOOM_TOGGLE] = NULL, /* "Toggle" */
    /* "Hold: the camera zooms in while you keep R2 held. Toggle: press R2 once to zoom in, press again to zoom out." */
    [UI_STR_ZOOM_TYPE_NOTE] = NULL,
    [UI_STR_OPT_CAMERA_RESET] = NULL, /* "Camera reset" */
    /* "On: click the right stick (R3) to bring the camera straight back to Ico." */
    [UI_STR_CAMERA_RESET_NOTE] = NULL,
    /* ---- new since v0.11.15: English until translated ---- */
    [UI_STR_OPT_YORDA_LOOK] = NULL, /* "Look at Yorda" */
    /* "Ico and the camera turn to Yorda without calling her. Hold: while you hold L3. Toggle: L3 starts and stops it." */
    [UI_STR_YORDA_LOOK_NOTE] = NULL,
    /* ---- new since v0.11.16: English until translated ---- */
    [UI_STR_OPT_KEYBOARD_P2] = NULL, /* "Keyboard for player 2" */
    /* "With Players 2: the keys you give Yorda under Remap controls move her, and stop moving Ico." */
    [UI_STR_KEYBOARD_P2_NOTE] = NULL,
    [UI_STR_REMAP_PLAYER] = NULL,      /* "Player" */
    [UI_STR_REMAP_P_ICO] = NULL,       /* "Ico" */
    [UI_STR_REMAP_P_YORDA] = NULL,     /* "Yorda" */
    [UI_STR_REMAP_PLAYER_NOTE] = NULL, /* "Left or Right: Ico’s controls or Yorda’s keys" */
    [UI_STR_REMAP_WALK] = NULL,        /* "Walk" */
    [UI_STR_REMAP_PRESS_KEY] = NULL,   /* "Press a key for Yorda…" */
    /* ---- new since v0.12.0: English until translated ---- */
    [UI_STR_OPT_CAMERA_INVERT_X] = NULL, /* "Invert camera left/right" */
    [UI_STR_OPT_CAMERA_INVERT_Y] = NULL, /* "Invert camera up/down" */
    /* "The controller, touch screen, mouse and keys turn the camera the other way. Menus and photo mode are not changed." */
    [UI_STR_CAMERA_INVERT_NOTE] = NULL,
    [UI_STR_OPT_LIGHT_BAR] = NULL, /* "Light bar" */
    /* "The controller's light follows the game: Yorda, a hit, a save, a game over. Off: the game leaves the light alone." */
    [UI_STR_LIGHT_BAR_NOTE] = NULL,
    [UI_STR_OPT_ZOOM_KEEP] = NULL, /* "Keep zoom between shots" */
    /* "In cutscenes, a zoom you hold with R2 (or turn on with Toggle) stays when the shot changes, instead of starting again." */
    [UI_STR_ZOOM_KEEP_NOTE] = NULL,
    /* ---- new since v0.12.1: English until translated ---- */
    [UI_STR_PAD_MISC1] = NULL,          /* "Extra 1" */
    [UI_STR_PAD_MISC2] = NULL,          /* "Extra 2" */
    [UI_STR_PAD_MISC3] = NULL,          /* "Extra 3" */
    [UI_STR_PAD_MISC4] = NULL,          /* "Extra 4" */
    [UI_STR_PAD_MISC5] = NULL,          /* "Extra 5" */
    [UI_STR_PAD_MISC6] = NULL,          /* "Extra 6" */
    [UI_STR_PAD_L2_FULL] = NULL,        /* "L2 (full)" */
    [UI_STR_PAD_R2_FULL] = NULL,        /* "R2 (full)" */
    [UI_STR_OPT_TRIGGER_STAGES] = NULL, /* "Trigger stages" */
    /* "Half: a light pull, as L2 or R2. Full: all the way down, a button of its own for Remap controls." */
    [UI_STR_TRIGGER_STAGES_NOTE] = NULL,
    [UI_STR_PAD_L2_HALF] = NULL, /* "L2 (half)" */
    [UI_STR_PAD_R2_HALF] = NULL, /* "R2 (half)" */
    [UI_STR_GRAPHICS_KEEP_WAIT] =
        NULL, /* "Keep these settings? Press any button to start the %d s countdown" */
    [UI_STR_SECTION_RA] = NULL, /* "RetroAchievements" */
    [UI_STR_RA_ABOUT] =
        NULL, /* "Earn the European disc's RetroAchievements on your account as you play. Casual mode only: no hardcore, no leaderboards. Nothing is sent to RetroAchievements until you sign in." */
    [UI_STR_RA_UNAVAILABLE] = NULL,    /* "RetroAchievements is not available on this system." */
    [UI_STR_RA_USER] = NULL,           /* "User name" */
    [UI_STR_RA_PASSWORD] = NULL,       /* "Password" */
    [UI_STR_RA_SIGN_IN] = NULL,        /* "Sign in" */
    [UI_STR_RA_SIGNING_IN] = NULL,     /* "Signing in as %s…" */
    [UI_STR_RA_SIGNED_IN] = NULL,      /* "Signed in as %s." */
    [UI_STR_RA_FAILED] = NULL,         /* "Sign-in failed: %s" */
    [UI_STR_RA_FAILED_PLAIN] = NULL,   /* "Sign-in failed. Check the user name and password." */
    [UI_STR_RA_SIGN_OUT] = NULL,       /* "Sign out" */
    [UI_STR_RA_SIGN_OUT_AGAIN] = NULL, /* "Press again to sign out" */
    [UI_STR_RA_GAME_NONE] = NULL,      /* "The achievements load when you play." */
    [UI_STR_RA_GAME_LOADING] = NULL,   /* "Loading the achievements…" */
    [UI_STR_RA_GAME_READY] = NULL,     /* "%d of %d achievements unlocked." */
    [UI_STR_RA_GAME_UNKNOWN] = NULL,   /* "RetroAchievements has no set for this disc." */
    [UI_STR_RA_GAME_FAILED] = NULL,    /* "The achievements could not be fetched." */
    [UI_STR_RA_REFUSED] = NULL,        /* "That character cannot be typed here." */
    [UI_STR_RA_FULL] = NULL,           /* "This field is full." */
    [UI_STR_RA_TYPE] = NULL,           /* "Type" */
    [UI_STR_RA_DELETE] = NULL,         /* "Delete" */
    [UI_STR_RA_DONE] = NULL,           /* "Done" */
    [UI_STR_RA_SPACE] = NULL,          /* "Space" */
    [UI_STR_RA_ACCOUNT] = NULL,        /* "Account: %s" */
    [UI_STR_RA_NOT_AVAILABLE] = NULL,  /* "RetroAchievements: not available" */
    [UI_STR_RA_ACH_NOT_CHECKED_NOTE] = NULL, /* "RetroAchievements does not track this one here." */
    [UI_STR_RA_ACH_POINTS] = NULL,           /* "Points: %d" */
    [UI_STR_RA_SIGN_IN_NOTE] =
        NULL, /* "Sign in to earn this disc's RetroAchievements as you play." */
    [UI_STR_RA_ACCOUNT_SIGN_IN] = NULL, /* "RetroAchievements: Sign in" */
    [UI_STR_ACH_COL_GAME] = NULL,       /* "Game" */
    [UI_STR_ACH_COL_ACCOUNT] = NULL,    /* "Account" */
    [UI_STR_ACH_MARK_ON] = NULL,        /* "●" */
    [UI_STR_ACH_MARK_OFF] = NULL,       /* "○" */
    [UI_STR_ACH_MARK_NONE] = NULL,      /* "–" */
    [UI_STR_ACH_NOT_ON_DISC] = NULL,    /* "Cannot be earned on this disc." */
    [UI_STR_ACH_FROM_ACCOUNT] = NULL,   /* "Unlocked from your RetroAchievements account." */
    /* ---- new since v0.12.1: English until translated ---- */
    [UI_STR_ACH_MOONLIT_GIRL] = NULL,      /* "Moonlit Girl" */
    [UI_STR_ACH_MOONLIT_GIRL_DESC] = NULL, /* "Free the strange pale girl from her cage" */
    [UI_STR_ACH_FLY_AWAY] = NULL,          /* "Fly Away" */
    [UI_STR_ACH_FLY_AWAY_DESC] = NULL,     /* "Breathe in the fresh air, don't mind the birds" */
    [UI_STR_ACH_SHORTCUT] = NULL,          /* "Shortcut, Got It" */
    [UI_STR_ACH_SHORTCUT_DESC] = NULL, /* "Connect the drawbridge after your exciting cage ride" */
    [UI_STR_ACH_PROPERTY_DAMAGE] = NULL,         /* "Property Damage" */
    [UI_STR_ACH_PROPERTY_DAMAGE_DESC] = NULL,    /* "Destroy the stairs in the Chandelier room" */
    [UI_STR_ACH_END_OF_HOPE] = NULL,             /* "End of All Hope" */
    [UI_STR_ACH_END_OF_HOPE_DESC] = NULL,        /* "Attempt to escape from the Castle" */
    [UI_STR_ACH_EXPLOSIVE_ENTRANCE] = NULL,      /* "Explosive Entrance" */
    [UI_STR_ACH_EXPLOSIVE_ENTRANCE_DESC] = NULL, /* "Open the way to the Graveyard" */
    [UI_STR_ACH_BACK_TO_LIFE] = NULL,            /* "Back to Life" */
    [UI_STR_ACH_BACK_TO_LIFE_DESC] = NULL,       /* "Escape the Shadows, onward to the Mill" */
    [UI_STR_ACH_COVER] = NULL,                   /* "It Looked Different on the Cover!" */
    [UI_STR_ACH_COVER_DESC] = NULL,              /* "Clear the path out of the Windmill" */
    [UI_STR_ACH_TWISTING_TURNS] = NULL,          /* "Twisting Turns" */
    /* "Get out of the Plaza. You shouldn't bring girls into the sewer young man..." */
    [UI_STR_ACH_TWISTING_TURNS_DESC] = NULL,
    [UI_STR_ACH_DONT_LOOK_DOWN] = NULL, /* "Just Don't Look Down!" */
    /* "Activate the switch to lower the chain in Stone Pillar" */
    [UI_STR_ACH_DONT_LOOK_DOWN_DESC] = NULL,
    [UI_STR_ACH_EMPTY_RAMPARTS] = NULL,         /* "Empty Ramparts" */
    [UI_STR_ACH_EMPTY_RAMPARTS_DESC] = NULL,    /* "Enjoy walking along the left side ramparts" */
    [UI_STR_ACH_RIDDLE_OF_STEEL] = NULL,        /* "Riddle of Steel" */
    [UI_STR_ACH_RIDDLE_OF_STEEL_DESC] = NULL,   /* "Obtain your first proper weapon" */
    [UI_STR_ACH_LIGHT_IN_THE_DARK] = NULL,      /* "Light in the Dark" */
    [UI_STR_ACH_LIGHT_IN_THE_DARK_DESC] = NULL, /* "Activate the Eastern Reflector" */
    [UI_STR_ACH_FAMILIAR_VENUE] = NULL,         /* "Familiar Venue" */
    /* "After your eastern adventures, proceed toward the Waterfall from the Drawbridge map" */
    [UI_STR_ACH_FAMILIAR_VENUE_DESC] = NULL,
    [UI_STR_ACH_BIG_DOOR] = NULL, /* "Big Door, Big Lever" */
    /* "Open the Sluice door. Hope you enjoyed that Piston Jump!" */
    [UI_STR_ACH_BIG_DOOR_DESC] = NULL,
    [UI_STR_ACH_MACE] = NULL,            /* "Mace-ive Advantage" */
    [UI_STR_ACH_MACE_DESC] = NULL,       /* "Obtain the secret Mace weapon [New Game Only]" */
    [UI_STR_ACH_POWERED_BY_LOVE] = NULL, /* "Powered by Love" */
    /* "Obtain the secret Light Saber weapon [New Game Plus Only]" */
    [UI_STR_ACH_POWERED_BY_LOVE_DESC] = NULL,
    [UI_STR_ACH_BELLY_OF_THE_BEAST] = NULL,      /* "Belly of the Beast" */
    [UI_STR_ACH_BELLY_OF_THE_BEAST_DESC] = NULL, /* "Enter the underground passage" */
    [UI_STR_ACH_PLATFORMING_BUMP] = NULL,        /* "Platforming Bump" */
    /* "Lower the Water Tower bridge thanks to the laws of physics" */
    [UI_STR_ACH_PLATFORMING_BUMP_DESC] = NULL,
    [UI_STR_ACH_RAMPART_FLIGHT] = NULL, /* "Rampart Flight" */
    /* "Exit the Water Tower and make your way toward the western ramparts" */
    [UI_STR_ACH_RAMPART_FLIGHT_DESC] = NULL,
    [UI_STR_ACH_FIRST_GATE] = NULL,        /* "First Gate" */
    [UI_STR_ACH_FIRST_GATE_DESC] = NULL,   /* "Open the first gate of the West Idol Stairs" */
    [UI_STR_ACH_SECOND_GATE] = NULL,       /* "Now Where Did I Put My Sword?" */
    [UI_STR_ACH_SECOND_GATE_DESC] = NULL,  /* "Open the second gate of the West Idol Stairs" */
    [UI_STR_ACH_BOMBS_AWAY] = NULL,        /* "Bombs Away" */
    [UI_STR_ACH_BOMBS_AWAY_DESC] = NULL,   /* "Use a bomb to open up the passage" */
    [UI_STR_ACH_PATH_IS_OPEN] = NULL,      /* "The Path Is Open" */
    [UI_STR_ACH_PATH_IS_OPEN_DESC] = NULL, /* "Activate the Western Reflector" */
    [UI_STR_ACH_FULL_LOOP] = NULL,         /* "Full Loop" */
    /* "Active the last Drawbridge lever, giving you access to all the castle shortcuts" */
    [UI_STR_ACH_FULL_LOOP_DESC] = NULL,
    [UI_STR_ACH_ROAD_TO_FREEDOM] = NULL,      /* "Road to Freedom" */
    [UI_STR_ACH_ROAD_TO_FREEDOM_DESC] = NULL, /* "Open the way and get your freedom" */
    [UI_STR_ACH_BLADE_KEY] = NULL,            /* "The Blade Key" */
    /* "Obtain the Queen Sword. You're not leaving this castle alone!" */
    [UI_STR_ACH_BLADE_KEY_DESC] = NULL,
    [UI_STR_ACH_LAST_HORNED_BOY] = NULL, /* "Only One Horned Boy Remains" */
    /* "Defeat all the Horned Shadows and make your way to the Queen" */
    [UI_STR_ACH_LAST_HORNED_BOY_DESC] = NULL,
    [UI_STR_ACH_LONG_LIVE_THE_QUEEN] = NULL,      /* "Long Live the Queen" */
    [UI_STR_ACH_LONG_LIVE_THE_QUEEN_DESC] = NULL, /* "The Queen is dead" */
    [UI_STR_ACH_YOU_WERE_THERE] = NULL,           /* "You Were There" */
    [UI_STR_ACH_YOU_WERE_THERE_DESC] = NULL,      /* "The End" */
    [UI_STR_ACH_WATERMELON] = NULL,               /* "Watermelon Sharing" */
    /* "Eating watermelons with a friend [New Game Plus Only]" */
    [UI_STR_ACH_WATERMELON_DESC] = NULL,
    [UI_STR_ACH_MASTER_OF_THE_CASTLE] = NULL, /* "Master of the Castle" */
    /* "Complete the game in 2h or less (in-game time)" */
    [UI_STR_ACH_MASTER_OF_THE_CASTLE_DESC] = NULL,
    /* ---- new since v0.12.2: English until translated ---- */
    [UI_STR_REMAP_SHORTCUTS] = NULL,   /* "Shortcuts" */
    [UI_STR_REMAP_STATE_SAVE] = NULL,  /* "Save state" */
    [UI_STR_REMAP_STATE_LOAD] = NULL,  /* "Load state" */
    [UI_STR_REMAP_STATES_PAGE] = NULL, /* "Save states page" */
    [UI_STR_REMAP_ACH_PAGE] = NULL,    /* "Achievements page" */
    /* ---- new since v0.12.2: English until translated ---- */
    /* "Changing the renderer restarts the game, and this moment cannot be saved. Change it from the title screen." */
    [UI_STR_GRAPHICS_RESTART_REFUSED] = NULL,
    /* ---- new since v0.12.4: English until translated ---- */
    [UI_STR_ISO_COPYING] = NULL,      /* "Copying the disc image" */
    [UI_STR_ISO_COPYING_LONG] = NULL, /* "This takes a few minutes" */
    [UI_STR_START_PICK] = NULL,       /* "Choose your ICO disc image" */
    [UI_STR_START_PICK_FILES] = NULL, /* "A .iso, .chd or .bin file" */
    [UI_STR_START_CHECKING] = NULL,   /* "Checking the disc image" */
    [UI_STR_START_PREPARING] = NULL,  /* "Preparing the game" */
    [UI_STR_START_BACK] = NULL,       /* "Press Back to stop" */
    [UI_STR_OPT_START_MUSIC] = NULL,  /* "Music while the game prepares" */
    /* "Music while the game gets ready. Tap or click the speaker at the top right, or press any button or M, to turn it off or on." */
    [UI_STR_START_MUSIC_NOTE] = NULL,
    /* ---- new since v0.12.6: English until translated ---- */
    [UI_STR_VAL_GRAPHICS_SOFTWARE] = NULL, /* "processor" */
    [UI_STR_SOFT_TITLE] = NULL,            /* "The graphics chip is not in use" */
    /* "The system is drawing every picture with the\nprocessor: no graphics driver is in use, so the\ngame will be very slow." */
    [UI_STR_SOFT_GENERIC] = NULL,
    /* "ChromeOS is not giving Linux the graphics chip.\n1. Type chrome://flags#crostini-gpu-support in\nChrome's address bar and set it to Enabled.\n2. Do not press the page's Restart button: it\ndoes not apply this, and Linux apps may show no\nwindow after it.\n3. Turn the Chromebook off and on again, then\nstart the game again." */
    [UI_STR_SOFT_NO_NODE] = NULL,
    /* "This Chromebook's Linux has the graphics chip, but\nthe game could not use it, so it will be very slow.\nThe game found no setting that fixes this. To let it\nlook again, set Options > Graphics > Graphics API to\nAutomatic, turn the Chromebook off and on again, then\nstart the game again. That may not help. Please send\nico-pc.log from the logs folder to\ngithub.com/nathanialf/ico-pc/issues" */
    [UI_STR_SOFT_NO_GROUP] = NULL,
    /* "Linux can reach the graphics chip, yet the\nsystem is drawing with the processor, so the game\nwill be very slow. The cause is not known here:\nplease send us ico-pc.log from the logs folder." */
    [UI_STR_SOFT_UNKNOWN] = NULL,
    /* "The processor draws every picture: no graphics chip is in use, so the game is very slow." */
    [UI_STR_GRAPHICS_API_SOFT_NOTE] = NULL,
    [UI_STR_PAD_TOUCHPAD] = NULL, /* "Touchpad" */
    /* ---- new since v0.12.6: English until translated ---- */
    [UI_STR_START_GUARD_TITLE] = NULL, /* "The game changed its graphics" */
    /* "%s did not start the last two times,\nso this start uses %s.\nYou can change it in the Options." */
    [UI_STR_START_GUARD_BODY] = NULL,
    /* ---- new since v0.12.6: English until translated ---- */
    [UI_STR_GRAPHICS_SOFT_WHY] = NULL, /* "Why is the game slow?" */
    /* "Shows the notice from the start again: why the graphics chip is not in use and what to do." */
    [UI_STR_GRAPHICS_SOFT_WHY_NOTE] = NULL,
    /* ---- new since v0.12.6: English until translated ---- */
    [UI_STR_REPORT_PICTURE_SAVED] = NULL,      /* "Picture saved for a bug report" */
    [UI_STR_REPORT_PICTURE_SAVED_BODY] = NULL, /* "The files are in this folder:\n%s" */
    /* "This folder is hidden. In the Files app, Ctrl + . (period) shows it." */
    [UI_STR_REPORT_PICTURE_HIDDEN] = NULL,
    /* ---- new since v0.12.6: English until translated ---- */
    /* "The processor is drawing every picture, so the game\nis very slow. You chose the Graphics API yourself.\nWith Automatic, the game looks for the graphics chip\nwhen it starts and says so if it cannot use it.\nSet Options > Graphics > Graphics API to Automatic,\nthen start the game again." */
    [UI_STR_SOFT_CHOSEN] = NULL,
    /* "The processor is drawing every picture, so the game\nis very slow. The game chooses how it draws when it\nstarts, so the next start may use the graphics chip.\nStart the game again to try it." */
    [UI_STR_SOFT_NEXT] = NULL,
    /* ---- new since v0.12.7: English until translated ---- */
    [UI_STR_OPT_STAGE_KEEP] = NULL, /* "Keep stage settings between areas" */
    /* "Values you change in the Debug menu's Stage Setting stay when the next area loads. Turning this off forgets them." */
    [UI_STR_OPT_STAGE_KEEP_NOTE] = NULL,
    /* ---- new since v0.12.7: English until translated ---- */
    /* "The graphics chip draws the game. Apply switches now; without Apply the choice is used from the next start." */
    [UI_STR_GRAPHICS_API_CHIP_NOTE] = NULL,
    /* "The processor is drawing every picture, so the game\nis very slow. This start did not try the graphics\nchip: with Vulkan the game cannot reach it on this\nChromebook. Set Options > Graphics > Graphics API to\nAutomatic, then close the game and start it again:\nit looks for the graphics chip only when it starts." */
    [UI_STR_SOFT_NOT_TRIED] = NULL,
    /* "The processor is still drawing every picture, so the\ngame is very slow. The game looks for the graphics\nchip only when it starts, and this start did not.\nClose the game and start it again: it then tries the\ngraphics chip with the Graphics API you chose." */
    [UI_STR_SOFT_TRY_NEXT] = NULL,
    /* ---- new since v0.12.7: English until translated ---- */
    /* "Watch the ending credits again. Start leaves them and comes back here." */
    [UI_STR_EXTRAS_CREDITS_NOTE] = NULL,
    /* ---- new since v0.12.8: English until translated ---- */
    [UI_STR_STATS_WAY] = NULL,          /* "3D scenes" */
    [UI_STR_STATS_WAY_UNTIMED] = NULL,  /* "direct, not timed yet" */
    [UI_STR_STATS_WAY_DIRECT] = NULL,   /* "direct, timed" */
    [UI_STR_STATS_WAY_STEPS] = NULL,    /* "two steps, timed" */
    [UI_STR_STATS_WAY_NEVER] = NULL,    /* "direct, can't be timed" */
    [UI_STR_STATES_LOADED_BACK] = NULL, /* "Slot %d loaded. Press again to go back." */
    [UI_STR_STATES_BACK_HOW] = NULL,    /* "Press again to go back." */
    [UI_STR_STATES_WENT_BACK] = NULL,   /* "Back to where you were" */
    [UI_STR_STATES_NOT_HERE] = NULL,    /* "A state cannot be saved here" */
    [UI_STR_STATES_ACT_BACK] = NULL,    /* "Bring back" */
    /* "Puts back the state Quick save replaced. The one here now is kept the same way." */
    [UI_STR_STATES_ACT_BACK_NOTE] = NULL,
    [UI_STR_STATES_BROUGHT_BACK] = NULL, /* "Slot %d has its earlier state again" */
    [UI_STR_REMAP_QUICK_SAVE] = NULL,    /* "Quick save" */
    [UI_STR_STATES_QUICK_HINT] = NULL,   /* "Quick save saves while you play." */
    [UI_STR_OPT_GAME_SPEED] = NULL,      /* "Game speed" */
    /* "How fast the game runs while you play. Cutscenes, menus and films keep their own speed. The Fast forward shortcut switches it on and off." */
    [UI_STR_GAME_SPEED_NOTE] = NULL,
    [UI_STR_REMAP_FAST_FORWARD] = NULL, /* "Fast forward" */
};
