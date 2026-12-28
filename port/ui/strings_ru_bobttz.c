/*
 * port/ui/strings_ru_bobttz.c
 *
 * The port's UI strings and the game's own menu words (every disc) in Russian,
 * translated by bob-ttz (GitHub issue 132), UTF-8: a community translation
 * (strings.h UI_LANG_COMMUNITY_FIRST, docs/TRANSLATING.md).  An id the
 * translation leaves empty, or one newer than its CSV, is NULL and takes
 * English at run time (strings.c ui_str_in).
 */
#include <stddef.h>

#include "strings.h"

const char *const ui_strings_ru_bobttz[UI_STR_COUNT] = {
    [UI_STR_NONE] = "",
    [UI_STR_SETTINGS] = "Настройки",
    [UI_STR_SECTION_DISPLAY] = "Экран",
    [UI_STR_SECTION_CONTROLS] = "Управление",
    [UI_STR_SECTION_GAMEPLAY] = "Игровой процесс",
    [UI_STR_SECTION_LANGUAGE] = "Язык",
    [UI_STR_BACK] = "Назад",
    [UI_STR_ON] = "Вкл",
    [UI_STR_OFF] = "Выкл",
    [UI_STR_OPT_PRESET] = "Профиль",
    [UI_STR_VAL_ORIGINAL] = "Исходный",
    [UI_STR_VAL_ENHANCED] = "Расширенный",
    [UI_STR_OPT_FULLSCREEN] = "Полный экран",
    [UI_STR_OPT_RESOLUTION] = "Разрешение",
    [UI_STR_OPT_ASPECT] = "Соотношение сторон",
    [UI_STR_OPT_VSYNC] = "Вертикальная синхронизация",
    [UI_STR_OPT_FILTERING] = "Фильтрация текстур",
    [UI_STR_OPT_FULL_HEIGHT] = "Полноразмерная картинка",
    [UI_STR_OPT_MIRROR] = "Зеркальный режим",
    [UI_STR_OPT_REMAP] = "Переназначить клавиши",
    [UI_STR_OPT_MOUSE_CAMERA] = "Управление камерой мышью",
    [UI_STR_OPT_VIBRATION] = "Вибрация",
    [UI_STR_OPT_STICK_FIX] = "Исправление аналогового стика",
    [UI_STR_OPT_YORDA] = "Тени никогда не хватают Йорду",
    [UI_STR_OPT_YORDA_NOTE] =
        "Для менее напряжённой игры. В некоторых сценах по сюжету всё ещё происходит захват.",
    [UI_STR_OPT_PIT_TIME] = "Время на спасение Йорды",
    [UI_STR_OPT_PIT_TIME_NOTE] =
        "Время от похищения Йорды Тенями до того как она утонет. В некоторых сценах время пропорционально меньше.",
    [UI_STR_OPT_SHADOW_SPEED] = "Скорость теней",
    [UI_STR_OPT_SHADOW_SPEED_NOTE] =
        "Как быстро тени перемещаются. Это не влияет на частоту их атак.",
    [UI_STR_VAL_SPEED_SLOWER] = "Медленнее",
    [UI_STR_VAL_SPEED_FASTER] = "Быстрее",
    [UI_STR_VAL_SPEED_FASTEST] = "Очень быстро",
    [UI_STR_LANG_EN] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_FR] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_DE] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_IT] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_ES] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_JA] = NULL, /* empty in the CSV: English */
    [UI_STR_OPT_DEVELOPER_MODE] = "Режим разработчика",
    [UI_STR_DEVELOPER_NOTE] = "В режиме разработчика получение достижений приостанавливается.",
    [UI_STR_POPUP_TEST_TITLE] = NULL, /* empty in the CSV: English */
    [UI_STR_POPUP_TEST_BODY] = NULL,  /* empty in the CSV: English */
    [UI_STR_SECTION_AUDIO] = "Аудио",
    [UI_STR_SECTION_ACHIEVEMENTS] = "Достижения",
    [UI_STR_OPT_VOLUME] = "Громкость",
    [UI_STR_OPT_MOUSE_SENS] = "Чувствительность мыши",
    [UI_STR_OPT_VIDEO_MODE] = "Режим видео",
    [UI_STR_VAL_PAL50] = "PAL 50 Гц",
    [UI_STR_VAL_60HZ] = "60 Гц",
    [UI_STR_OPT_FRAMERATE] = "Частота кадров",
    [UI_STR_VAL_WINDOW] = "Оконное",
    [UI_STR_VAL_AUTO] = "Автоматическое",
    [UI_STR_VAL_TRILINEAR] = "Трилинейная",
    [UI_STR_VAL_ANISOTROPIC] = "Анизотропная",
    [UI_STR_LANGUAGE_NOTE] = "Субтитры и текст самой игры изменятся при следующей загрузке.",
    [UI_STR_OPT_MENU_LANGUAGE] = "Язык меню",
    [UI_STR_MENU_LANGUAGE_NOTE] =
        "Язык меню, справки в фоторежиме и сообщений. Собственный текст игры всегда совпадает с текстом на диске.",
    [UI_STR_OPT_DISC] = "Диск",
    [UI_STR_DISC_NOTE] =
        "Какой диск воспроизводить при установке более одного диска. Изменения вступят в силу при следующем запуске.",
    [UI_STR_DISC_PAL] = NULL,   /* empty in the CSV: English */
    [UI_STR_DISC_JPN] = NULL,   /* empty in the CSV: English */
    [UI_STR_DISC_KOR] = NULL,   /* empty in the CSV: English */
    [UI_STR_DISC_NTSC] = NULL,  /* empty in the CSV: English */
    [UI_STR_DISC_AUG6] = NULL,  /* empty in the CSV: English */
    [UI_STR_DISC_JUN26] = NULL, /* empty in the CSV: English */
    [UI_STR_DISC_CN] = NULL,    /* empty in the CSV: English */
    [UI_STR_REMAP_KEYBOARD] = "Клавиатура",
    [UI_STR_REMAP_GAMEPAD] = "Контроллер",
    [UI_STR_REMAP_HINT] = "Крест: изменить    Квадрат: очистить    Треугольник: назад",
    [UI_STR_REMAP_HINT_CIRCLE] = "Круг: изменить    Квадрат: очистить    Треугольник: назад",
    [UI_STR_REMAP_MENU_NOTE] =
        "В меню кнопки на контроллере и крестовина всегда отображаются в соответствии с их положением.",
    [UI_STR_REMAP_PRESS] = "Нажмите клавишу…",
    [UI_STR_REMAP_RESET] = "Сбросить настройки",
    [UI_STR_OPT_TOUCH_MODE] = "Сенсорное управление",
    [UI_STR_OPT_TOUCH_SIZE] = "Размер сенсорных клавиш",
    [UI_STR_OPT_TOUCH_OPACITY] = "Прозрачность сенсорных клавиш",
    [UI_STR_VAL_ALWAYS] = "Всегда",
    [UI_STR_VAL_SMALL] = "Маленький",
    [UI_STR_VAL_MEDIUM] = "Средний",
    [UI_STR_VAL_LARGE] = "Большой",
    [UI_STR_TOUCH_NOTE] = "Авто-скрытие сенсорных клавиш при подключении контроллера.",
    [UI_STR_BTN_CROSS] = "Крест",
    [UI_STR_BTN_CIRCLE] = "Круг",
    [UI_STR_BTN_SQUARE] = "Квадрат",
    [UI_STR_BTN_TRIANGLE] = "Треугольник",
    [UI_STR_BTN_START] = NULL,  /* empty in the CSV: English */
    [UI_STR_BTN_SELECT] = NULL, /* empty in the CSV: English */
    [UI_STR_BTN_DPAD] = NULL,   /* empty in the CSV: English */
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
    [UI_STR_PAD_L3] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_R3] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_L1] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_R1] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_DPAD_UP] = "D-pad Вверх",
    [UI_STR_PAD_DPAD_DOWN] = "D-pad Вниз",
    [UI_STR_PAD_DPAD_LEFT] = "D-pad Влево",
    [UI_STR_PAD_DPAD_RIGHT] = "D-pad Вправо",
    [UI_STR_PAD_L2] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_R2] = NULL, /* empty in the CSV: English */
    [UI_STR_PAD_LSTICK_LEFT] = "Левый стик Влево",
    [UI_STR_PAD_LSTICK_RIGHT] = "Левый стик Вправо",
    [UI_STR_PAD_LSTICK_UP] = "Левый стик Вверх",
    [UI_STR_PAD_LSTICK_DOWN] = "Левый стик Вниз",
    [UI_STR_PAD_RSTICK_LEFT] = "Правый стик Влево",
    [UI_STR_PAD_RSTICK_RIGHT] = "Правый стик Вправо",
    [UI_STR_PAD_RSTICK_UP] = "Правый стик Вверх",
    [UI_STR_PAD_RSTICK_DOWN] = "Правый стик Вниз",
    [UI_STR_VAL_UNCAPPED] = "Неограниченный",
    [UI_STR_FPS_UNIT] = NULL, /* empty in the CSV: English */
    [UI_STR_VIDEO_MODE_TITLE_ONLY] = "только заголовок",
    [UI_STR_ACH_LOCKED] = "Заблокировано",
    [UI_STR_MIRROR_SCREEN] =
        "Игра проходит в отражённом виде слева направо. Настройки сохраняются в файле сохранения.",
    [UI_STR_OPT_NEWGAME_PLUS] = "Новая игра+",
    /* longer than a note holds (two lines, 255 bytes): English until shortened */
    [UI_STR_NEWGAME_PLUS_SCREEN] =
        "«Новая игра+»: второе путешествие (перевод слов Йорды, новые предметы и концовка). «Выкл» оставляет первое путешествие даже после финала.",
    [UI_STR_NEWGAME_START] = "Начать",
    [UI_STR_NEWGAME_START_SCREEN] = "Начинает новую игру с выбранными выше настройками.",
    [UI_STR_OPT_CRT] = "ЭЛТ фильтр",
    [UI_STR_OPT_CRT_STRENGTH] = "Сила ЭЛТ фильтра",
    [UI_STR_OPT_TONE_GAMMA] = "Гамма",
    [UI_STR_OPT_TONE_BRIGHTNESS] = "Яркость",
    [UI_STR_OPT_TONE_CONTRAST] = "Контрастность",
    [UI_STR_OPT_TONE_SATURATION] = "Насыщенность",
    [UI_STR_OPT_TONE_NOTE] =
        "50 — исходное значение. Нажмите Квадрат для сброса. Влияет в том числе на ЭЛТ-фильтр. Текст не меняется.",
    [UI_STR_VAL_CRT_SCANLINES] = NULL, /* empty in the CSV: English */
    [UI_STR_VAL_CRT_CONSUMER] = NULL,  /* empty in the CSV: English */
    [UI_STR_VAL_CRT_TRINITRON] = NULL, /* empty in the CSV: English */
    [UI_STR_VAL_CRT_PVM] = NULL,       /* empty in the CSV: English */
    [UI_STR_VAL_CRT_SHADOW] = NULL,    /* empty in the CSV: English */
    [UI_STR_VAL_CUSTOM] = "Пользовательский",
    [UI_STR_RESOLUTION_CRT_NOTE] =
        "Фильтр ЭЛТ: собственные пиксели PS2, разрешение 1x во время работы.",
    [UI_STR_QUIT_DESKTOP] = "Выход на рабочий стол",
    [UI_STR_QUIT_CONFIRM] = "Выйти на рабочий стол?",
    [UI_STR_OPT_CIRCLE_BACK] = "Круг для действия Назад",
    [UI_STR_CIRCLE_BACK_NOTE] = "Круг (кнопка B) также как и Треугольник возвращают назад.",
    [UI_STR_MT_LANG_ENGLISH] = NULL,  /* empty in the CSV: English */
    [UI_STR_MT_LANG_FRANCAIS] = NULL, /* empty in the CSV: English */
    [UI_STR_MT_LANG_DEUTSCH] = NULL,  /* empty in the CSV: English */
    [UI_STR_MT_LANG_ITALIANO] = NULL, /* empty in the CSV: English */
    [UI_STR_MT_LANG_ESPANOL] = NULL,  /* empty in the CSV: English */
    [UI_STR_MT_HZ50] = "50 Гц",
    [UI_STR_MT_HZ60] = "60 Гц",
    [UI_STR_MT_NO_CARD] = "Отсутствует Карта памяти (PS2)",
    [UI_STR_MT_NEED_START] = "По крайней мере 360КБ необходимо\nдля сохранение\nВы хотите начать?",
    [UI_STR_MT_NO_SPACE_START] =
        "Недостаточно места\nна Карте памяти (PS2).\nПо крайней мере 360КБ необходимо\nдля сохранение\nВы хотите начать?",
    [UI_STR_MT_YES] = "Да",
    [UI_STR_MT_NO] = "Нет",
    [UI_STR_MT_VIBRATION] = "Вибрация",
    [UI_STR_MT_ACTIVATE] = "Активировать",
    [UI_STR_MT_DEACTIVATE] = "Деактивировать",
    [UI_STR_MT_CONTINUE] = "Продолжить",
    [UI_STR_MT_NEW_GAME] = "Новая игра",
    [UI_STR_MT_DO_NOT_REMOVE] = "Не извлекайте\nКарту памяти (PS2)\nи не отключайте питание",
    [UI_STR_MT_ACCESSING] = "Доступ",
    [UI_STR_MT_LOC_OLD_BRIDGE] = "Старый мост",
    [UI_STR_MT_LOC_TROLLEY_A] = "Вагонетка 2",
    [UI_STR_MT_LOC_MAIN_GATE] = "Главные ворота",
    [UI_STR_MT_LOC_GRAVEYARD] = "Кладбище",
    [UI_STR_MT_LOC_WINDMILL] = "Мельница",
    [UI_STR_MT_LOC_STONE_PILLAR] = "Каменный столб",
    [UI_STR_MT_LOC_EAST_ARENA] = "Восточная арена",
    [UI_STR_MT_LOC_EAST_REFLECTOR] = "Восточный отражатель",
    [UI_STR_MT_LOC_WATERFALL] = "Водопад",
    [UI_STR_MT_LOC_GONDOLA] = "Гондола",
    [UI_STR_MT_LOC_WATER_TOWER] = "Водонапорная башня",
    [UI_STR_MT_LOC_WEST_IDOL_STAIRS] = "Восточные ступени идола",
    [UI_STR_MT_LOC_TROLLEY_B] = "Вагонетка 1",
    [UI_STR_MT_LOC_CRANE] = "Подъёмный кран",
    [UI_STR_MT_LOC_SANDY_BEACH] = "Песчаный пляж",
    [UI_STR_MT_SLOT_1] = NULL, /* empty in the CSV: English */
    [UI_STR_MT_SLOT_2] = NULL, /* empty in the CSV: English */
    [UI_STR_MT_OK] = "ОК",
    [UI_STR_MT_BACK] = "Назад",
    [UI_STR_MT_SELECT_SLOT] = "Выберите слот MEMORY CARD.",
    [UI_STR_MT_SELECT_LOAD] = "Выберите файл для загрузки",
    [UI_STR_MT_NO_SAVE_DATA] = "Сохпанения отсутствуют",
    [UI_STR_MT_LOADING] = "Загрузка",
    [UI_STR_MT_SAVE_Q] = "Сохранить?",
    [UI_STR_MT_NO_SPACE] = "Недостаточно места\nна Карте памяти (PS2).",
    [UI_STR_MT_NEED_360] = "(Требуется 360КБ или больше)",
    [UI_STR_MT_SELECT_SAVE] = "Выберите файл сохранения",
    [UI_STR_MT_OVERWRITE] = "Сохранение перезапишет\n данные в этом файле.\n Согласны?",
    [UI_STR_MT_NOT_FORMATTED] = "Карта памяти (PS2)\nне отформатирована\nФорматировать?",
    [UI_STR_MT_FORMATTING] = "Форматирование",
    [UI_STR_MT_SAVING] = "Сохранение",
    [UI_STR_MT_FILE_SAVED] = "Файл сохранен.",
    [UI_STR_MT_RESUME_GAME] = "Продолжить игру",
    [UI_STR_MT_END_GAME] = "Закончить игру",
    [UI_STR_MT_GAME_WILL_END] = "Игра будет завершена.\nСогласны?",
    [UI_STR_MT_SAVE_FAILED] = "Сохранение не удалось.",
    [UI_STR_MT_FORMAT_FAILED] = "Форматирование не удалось.",
    [UI_STR_MT_LOAD_FAILED] = "Загрузка данных не удалась",
    [UI_STR_MT_NO_ACCESS] = "Отсутствует доступ к\nКарте Памяти (PS2)",
    [UI_STR_MT_OPTIONS] = "Настройки",
    [UI_STR_MT_PAUSE_BACK] = "Назад",
    [UI_STR_MT_FILM_EFFECT] = "Эффект плёнки",
    [UI_STR_MT_SOUND] = "Звук",
    [UI_STR_MT_STEREO] = "Стерео",
    [UI_STR_MT_MONO] = "Моно",
    [UI_STR_MT_HOLD_TYPE] = "Тип удержания",
    [UI_STR_MT_BUTTON_CONFIG] = "Настройка кнопок",
    [UI_STR_MT_BRIGHTNESS] = "Яркость",
    [UI_STR_MT_PLAYERS] = "Игроки",
    [UI_STR_MT_JUMP] = "Прыжок",
    [UI_STR_MT_ATTACK] = "Атака",
    [UI_STR_MT_ACTION] = "Действие",
    [UI_STR_MT_RELEASE] = "Освободить",
    [UI_STR_MT_HOLD_HAND_CALL] = "Удерживать руку / Позвать",
    [UI_STR_MT_ZOOM] = "Приблизить",
    [UI_STR_MT_DEFAULT] = "Стандартные",
    [UI_STR_MT_ADJUST_HINT] = "Регулировка с помощью клавиш направления",
    [UI_STR_MT_DARK] = "Темнее",
    [UI_STR_MT_LIGHT] = "Светлее",
    [UI_STR_MT_CONTINUE_Q] = "Продолжить?",
    [UI_STR_MT_DIGIT_0] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_1] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_2] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_3] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_4] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_5] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_6] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_7] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_8] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_9] = NULL,   /* empty in the CSV: English */
    [UI_STR_MT_DIGIT_10] = NULL,  /* empty in the CSV: English */
    [UI_STR_MT_COLON] = NULL,     /* empty in the CSV: English */
    [UI_STR_MT_VAL_A] = NULL,     /* empty in the CSV: English */
    [UI_STR_MT_VAL_B] = NULL,     /* empty in the CSV: English */
    [UI_STR_MT_PLAYERS_1] = NULL, /* empty in the CSV: English */
    [UI_STR_MT_PLAYERS_2] = NULL, /* empty in the CSV: English */
    [UI_STR_EXTRAS] = "Дополнительные материалы",
    [UI_STR_EXTRAS_MUSIC] = "Музыка",
    [UI_STR_EXTRAS_MODELS] = "Модели",
    [UI_STR_EXTRAS_CREDITS] = "Титры",
    [UI_STR_EXTRAS_LOCKED_NOTE] = "Завершите игры для разблокировки",
    [UI_STR_OPT_MUSIC_VOL] = "Громкость музыки",
    [UI_STR_OPT_EFFECTS_VOL] = "Громкость эффектов",
    [UI_STR_OPT_VOICE_VOL] = "Громкость голосов",
    [UI_STR_OPT_OUTPUT] = "Вывод звука",
    [UI_STR_VAL_STEREO] = "Стерео",
    [UI_STR_VAL_MONO] = "Моно",
    [UI_STR_OPT_DEVICE] = "Выходное устройство",
    [UI_STR_VAL_DEFAULT_DEVICE] = "Стандартное",
    [UI_STR_VAL_DEFAULT] = "Стандартное",
    [UI_STR_GAL_SOUNDTRACK] = "Саундтрек",
    [UI_STR_GAL_SCENE] = "Звуки сцены",
    [UI_STR_GAL_AMBIENCE] = "Окружение",
    [UI_STR_GAL_VOICE] = "Голос",
    [UI_STR_GAL_SE] = "Звуковые эффекты",
    [UI_STR_GAL_PLAYING] = "Проигрывается",
    [UI_STR_GAL_STOPPED] = "Остановлено",
    [UI_STR_GAL_EMPTY] = "Звуковые таблицы игры не загружены.",
    [UI_STR_GAL_PAUSED] = "Приостановлено",
    [UI_STR_HINT_PLAY] = "Воспроизвести",
    [UI_STR_HINT_PAUSE] = "Пауза",
    [UI_STR_HINT_STOP] = "Стоп",
    [UI_STR_HINT_PREV] = "Предыдущий",
    [UI_STR_HINT_NEXT] = "Следующий",
    [UI_STR_HINT_SECTION] = "Раздел",
    [UI_STR_MV_ANIMATION] = "Анимация",
    [UI_STR_MV_LOOP] = "Зациклить",
    [UI_STR_MV_FRAME] = "Кадр",
    [UI_STR_MV_NO_ANIMATIONS] = "Нет анимаций",
    [UI_STR_MV_HINT_VIEW] = "Просмотреть",
    [UI_STR_MV_HINT_TITLE] = "Стартовый экран",
    [UI_STR_MV_HINT_PLAY] = "Воспроизвести",
    [UI_STR_MV_HINT_TURN] = "Правый стик: поворот",
    [UI_STR_MV_HINT_ZOOM] = "Приблизить",
    [UI_STR_MV_HINT_MOVE] = "Левый стик: двигать",
    [UI_STR_MV_HINT_SAVE] = "Select: сохранить файлы модели",
    [UI_STR_MV_SAVED_FMT] = "Сохранено %d файлов в %s",
    [UI_STR_MV_SAVED_NONE] = "Ничего не сохранено",
    [UI_STR_MV_ICO] = "Ико",
    [UI_STR_MV_YORDA] = "Йорда",
    [UI_STR_MV_QUEEN] = "Королева",
    [UI_STR_MV_SHADOW] = "Тень",
    [UI_STR_MV_SHADOW_WINGED] = "Крылатая тень",
    [UI_STR_MV_SHADOW_HORNED] = "Рогатая тень",
    [UI_STR_MV_SHADOW_HORNED_WINGED] = "Крылатая рогатая тень",
    [UI_STR_MV_SHADOW_BULL] = "Тень бык",
    [UI_STR_MV_SHADOW_BULL_WINGED] = "Крылатая тень бык",
    [UI_STR_MV_SHADOW_LARVA] = "Тень личинка",
    [UI_STR_MV_SHADOW_BUTTERFLY] = "Тень бабочка",
    [UI_STR_MV_SHADOW_SLUG] = "Тень слизняк",
    [UI_STR_MV_SHADOW_BONES] = "Тень скелет",
    [UI_STR_MV_BIRD] = "Птица",
    [UI_STR_MV_GUARD] = "Страж",
    [UI_STR_MV_CAGE] = "Клетка",
    [UI_STR_MV_BOMB] = "Бомба",
    [UI_STR_MV_POT] = "Горшок",
    [UI_STR_MV_BARREL] = "Бочка",
    [UI_STR_MV_LEVER] = "Рычаг",
    [UI_STR_MV_SWORD] = "Меч",
    [UI_STR_MV_MAGIC_SWORD] = "Магический меч (меч Королевы)",
    [UI_STR_MV_COUCH] = "Каменный диван",
    [UI_STR_PHOTO_MODE] = "Фото-режим",
    [UI_STR_PHOTO_FOV] = "Поле зрения %d°",
    [UI_STR_PHOTO_SAVED] = "Снимок сохранён",
    [UI_STR_PHOTO_FAILED] = "Снимок не сохранён",
    [UI_STR_PHOTO_CAM_FREE] = "Свободная камера",
    [UI_STR_PHOTO_CAM_ORBIT] = "Круговая камера",
    [UI_STR_PHOTO_SPEED] = "скорость %s",
    [UI_STR_PHOTO_SPEED_SLOW] = "Медленно",
    [UI_STR_PHOTO_SPEED_NORMAL] = "Нормально",
    [UI_STR_PHOTO_SPEED_FAST] = "Быстро",
    [UI_STR_OPT_BRIGHTNESS] = "Яркость",
    [UI_STR_OPT_HOLD_TYPE] = "Тип удержания",
    [UI_STR_OPT_BUTTON_CONFIG] = "Настройка кнопок",
    [UI_STR_OPT_FILM_EFFECT] = "Эффект плёнки",
    [UI_STR_OPT_PLAYERS] = "Игроки",
    [UI_STR_OPT_ACH_POPUPS] = "Уведомления о достижениях",
    [UI_STR_VAL_HOLD_A] = "A (удержание)",
    [UI_STR_VAL_HOLD_B] = "B (переключение)",
    [UI_STR_VAL_HOLD_DISC_A] = "Как на диске (A)",
    [UI_STR_VAL_HOLD_DISC_B] = "Как на диске (B)",
    [UI_STR_HOLD_TYPE_NOTE] =
        "A: удерживайте R1 чтобы держать Йорду за руку. B: нажмите R1 однократно чтобы взять её руку, нажмите снова чтобы отпустить.",
    [UI_STR_STICK_FIX_ALSO_NOTE] = "Также в разделе Игровой процесс.",
    [UI_STR_ACH_POPUPS_ALSO_NOTE] = "Также в разделе Достижения.",
    [UI_STR_PLAYERS_NOTE] = "2: второй контроллер управляет Йордой.",
    [UI_STR_BUTTON_CONFIG_NOTE] =
        "Раскладка кнопок игры, сохраненная в вашем файле сохранения. Она применяется поверх переназначения кнопок управления.",
    [UI_STR_OPT_TEXTURE_PACK] = "Пакет текстур",
    [UI_STR_VAL_NONE_INSTALLED] = "Не установлен",
    [UI_STR_TEXTURE_PACK_NOTE] = "Паки PCSX2: скопируйте %s в папку textures",
    [UI_STR_OPT_DUMP_TEXTURES] = "Дамп текстур",
    [UI_STR_DUMP_TEXTURES_NOTE] =
        "Для мододелов: сохраняйте каждую текстуру под тем же именем что и в PCSX2 по пути textures/%s/dumps в пользовательской папке.",
    [UI_STR_OPT_MODEL_PACK] = "Пакет моделей",
    [UI_STR_MODEL_PACK_NOTE] = "Пакет моделей: скопируйте %s в папку models",
    [UI_STR_OPT_DUMP_MODELS] = "Дамп моделей",
    [UI_STR_DUMP_MODELS_NOTE] =
        "Для мододелов: сохраняйте каждую модель в glTF формате по пути models/%s/dumps в пользовательской папке.",
    [UI_STR_OPT_REPORT_PICTURE] = "Сохранить снимок для отчета об ошибке",
    [UI_STR_REPORT_PICTURE_NOTE] =
        "Через 3 секунды сохраняет изображение и лог в ZIP-архив в папку:\n%s",
    [UI_STR_REPORT_PICTURE_ARMED] = "Снимок через 3 секунды",
    [UI_STR_REPORT_PICTURE_ARMED_BODY] =
        "Покинуть это меню.\nZIP-архив будет сохранен в папку:\n%s",
#if ICO_RC_TOOLS
    [UI_STR_OPT_SHARE_REPORT] = "Отправить сообщение об ошибке",
    [UI_STR_SHARE_REPORT_NOTE] =
        "Открывает меню «Поделиться» с логом и новейшим архивом изображений в формате ZIP, который можно отправить по электронной почте или в чат.",
#endif
    [UI_STR_SECTION_EFFECTS] = "Эффекты",
    [UI_STR_SECTION_PICTURE] = "Изображение",
    [UI_STR_SECTION_DEVELOPER] = "Для разработчиков",
    [UI_STR_OPT_EFFECT_GLOW] = "Свечение",
    [UI_STR_OPT_EFFECT_DEPTH_OF_FIELD] = "Глубина поля",
    [UI_STR_OPT_EFFECT_SOFTENING] = "Смягчение экрана",
    [UI_STR_OPT_EFFECT_MOTION_BLUR] = "Размытие в движении",
    [UI_STR_OPT_EFFECT_FOG] = "Туман",
    [UI_STR_EFFECTS_NOTE] =
        "Встроенные в игру эффекты изображения. В режиме «Всё включено» используется изображение с PS2",
    [UI_STR_STATS_PLAY_TIME] = "Времени в игре",
    [UI_STR_STATS_DEATHS] = "Смерти",
    [UI_STR_STATS_CAPTURES] = "Йорда схвачена",
    [UI_STR_STATS_SAVES] = "Число сохранений",
    [UI_STR_STATS_ENEMIES] = "Число побежденных противников",
    [UI_STR_STATS_AREA] = "Зона",
    [UI_STR_PHOTO_ACT_MOVE] = "двигать",
    [UI_STR_PHOTO_ACT_LOOK] = "вращать",
    [UI_STR_PHOTO_ACT_RISE] = "поднять и опустить",
    [UI_STR_PHOTO_ACT_CIRCLE] = "вращать по кругу",
    [UI_STR_PHOTO_ACT_NEARFAR] = "ближе, дальше и по сторонам",
    [UI_STR_PHOTO_ACT_ZOOM] = "приблизить",
    [UI_STR_PHOTO_ACT_ROLL] = "наклонить",
    [UI_STR_PHOTO_ACT_SWITCH] = "круговая или свободная камера",
    [UI_STR_PHOTO_ACT_SPEED] = "скорость",
    [UI_STR_PHOTO_ACT_RESET] = "сброс",
    [UI_STR_PHOTO_ACT_SAVE] = "сохранить снимок",
    [UI_STR_PHOTO_ACT_HIDE] = "скрыть панель (запомнится)",
    [UI_STR_PHOTO_ACT_BACK] = "назад",
    [UI_STR_PHOTO_ACT_FILM] = "эффект плёнки (запомнится)",
    [UI_STR_PHOTO_FILM_DEJA] = "Дежа вю",
    [UI_STR_PHOTO_MOUSE_PREFIX] = "Мышь",
    [UI_STR_PHOTO_UP] = "Вверх",
    [UI_STR_PHOTO_DOWN] = "Вниз",
    [UI_STR_PHOTO_RIGHT] = "Вправо",
    [UI_STR_SECTION_CHARACTERS] = "Кастомизация персонажа",
    [UI_STR_CHAR_ICO_SKIN] = "Ико: Кожа",
    [UI_STR_CHAR_ICO_PONCHO_NAVY] = "Ико: Пончо, нави",
    [UI_STR_CHAR_ICO_PONCHO_PINK] = "Ико: Пончо, розовый",
    [UI_STR_CHAR_ICO_PONCHO_LIGHT] = "Ико: Пончо, светлый",
    [UI_STR_CHAR_ICO_PONCHO_DARK] = "Ико: Пончо, темный",
    [UI_STR_CHAR_ICO_TUNIC] = "Ико: Туника",
    [UI_STR_CHAR_ICO_SHORTS] = "Ико: Шорты",
    [UI_STR_CHAR_YORDA_SKIN] = "Йорда: Кожа",
    [UI_STR_CHAR_YORDA_DRESS] = "Йорда: Платье",
    [UI_STR_CHAR_RANDOMIZE] = "Случайно",
    [UI_STR_CHAR_RESET] = "Сброс к изначальным значениям",
    [UI_STR_CHAR_TONE] = "Тон %d",
    [UI_STR_CHAR_NOTE_TITLE] = "Цвета в игре применяются мгновенно.",
    [UI_STR_CHAR_NOTE_PAUSE] = "Цвета за этим меню меняются по мере вашего выбора.",
    [UI_STR_CHAR_NOTE_PACK] =
        "Пакет текстур активирован. Если в нём присутствуют текстуры Ико и Йорды, они заменяют выбранные цвета.",
    [UI_STR_COLOUR_RED] = "Красный",
    [UI_STR_COLOUR_CRIMSON] = "Багровый",
    [UI_STR_COLOUR_ROSE] = "Розоватый",
    [UI_STR_COLOUR_PINK] = "Розовый",
    [UI_STR_COLOUR_MAGENTA] = "Магента",
    [UI_STR_COLOUR_PLUM] = "Сливовый",
    [UI_STR_COLOUR_VIOLET] = "Фиолетовый",
    [UI_STR_COLOUR_INDIGO] = "Индиго",
    [UI_STR_COLOUR_NAVY] = "Нави",
    [UI_STR_COLOUR_BLUE] = "Синий",
    [UI_STR_COLOUR_SKY] = "Голубой",
    [UI_STR_COLOUR_TEAL] = "Бирюзовый",
    [UI_STR_COLOUR_CYAN] = "Циан",
    [UI_STR_COLOUR_GREEN] = "Зеленый",
    [UI_STR_COLOUR_MOSS] = "Болотный",
    [UI_STR_COLOUR_OLIVE] = "Оливковый",
    [UI_STR_COLOUR_GOLD] = "Золотой",
    [UI_STR_COLOUR_ORANGE] = "Оранжевый",
    [UI_STR_COLOUR_RUST] = "Ржавый",
    [UI_STR_COLOUR_BROWN] = "Коричневый",
    [UI_STR_COLOUR_SAND] = "Песочный",
    [UI_STR_COLOUR_WHITE] = "Белый",
    [UI_STR_COLOUR_GREY] = "Серый",
    [UI_STR_COLOUR_BLACK] = "Черный",
    [UI_STR_CHAR_SWITCH_YORDA] = "Переключить на Йорду",
    [UI_STR_CHAR_SWITCH_ICO] = "Переключить на Ико",
    [UI_STR_CHAR_HINT_COLOUR] = "Цвет",
    [UI_STR_CHAR_HINT_CHARACTER] = "Персонаж",
    [UI_STR_OPT_WINDOW_MODE] = "Режим окна",
    [UI_STR_VAL_WINDOWED] = "Оконный режим",
    [UI_STR_VAL_BORDERLESS] = "Безрамочный",
    [UI_STR_OPT_EFFECT_CINEMATIC_BARS] = "Кинематографичные полосы",
    [UI_STR_OPT_FULL_PIXEL] = "Полный пиксель (точное разрешение экрана в пикселях)",
    [UI_STR_SECTION_GRAPHICS] = "Графика",
    [UI_STR_OPT_GRAPHICS_API] = "API графики",
    [UI_STR_VAL_GRAPHICS_AUTOMATIC] = "Автоматически",
    [UI_STR_GRAPHICS_API_NOTE] =
        "Принять переключает сразу; без принятия выбор используется со следующего запуска.",
    [UI_STR_OPT_GRAPHICS_ADAPTER] = "Графический адаптер",
    [UI_STR_GRAPHICS_ADAPTER_NOTE] =
        "Выбор графического адаптера. Принять переключает сразу; без принятия выбор используется со следующего запуска.",
    [UI_STR_GRAPHICS_ADAPTER_FAILED] = "Не удалось запустить графический адаптер %s; %s остаётся",
    [UI_STR_GRAPHICS_APPLY] = "Принять",
    [UI_STR_GRAPHICS_APPLY_NOTE] =
        "Переключается, не выходя из игры. Небольшая пауза — это нормально.",
    [UI_STR_GRAPHICS_KEEP_ASK] = "Оставить выбранные настройки? Сброс через %d с",
    [UI_STR_GRAPHICS_KEEP] = "Оставить",
    [UI_STR_GRAPHICS_REVERT] = "Сброс",
    [UI_STR_GRAPHICS_FAILED] = "Не удалось запустить рендерер %s; %s остается включённым.",
    [UI_STR_SECTION_GPU_DRIVER] = "Графический драйвер",
    [UI_STR_OPT_GPU_DRIVER] = "Драйвер",
    [UI_STR_VAL_GPU_BUILTIN] = "Встроенный",
    [UI_STR_GPU_DRIVER_ADD] = "Добавить драйвер",
    [UI_STR_GPU_DRIVER_REMOVE] = "Удалить драйвер",
    [UI_STR_GPU_DRIVER_NOTE] =
        "Только для графики Adreno. Будет использоваться со следующего запуска.",
    [UI_STR_GPU_DRIVER_ADDED] = "Драйвер добавлен",
    [UI_STR_GPU_DRIVER_BAD] = "Выбранный файл не является драйвером.",
    [UI_STR_GPU_DRIVER_REMOVED] = "Драйвер удален",
    [UI_STR_GPU_DRIVER_FAILED] =
        "Выбранный вами драйвер не запустился в прошлый раз. Используется собственный драйвер телефона.",
    [UI_STR_GPU_DRIVER_NOSPACE] = "Недостаточно места для добавления этого драйвера.",
    [UI_STR_GPU_DRIVER_NO_PICKER] =
        "Не удалось открыть окно выбора файлов. Вместо этого вы можете скопировать zip-файл драйвера в папку drivers игры: %s",
    [UI_STR_GPU_DRIVER_NO_PICKER_APP] =
        "Ни одно приложение на этом устройстве не может выбрать файл. Вместо этого скопируйте zip-файл драйвера в папку drivers игры: %s",
    [UI_STR_GPU_DRIVER_UNREADABLE] =
        "Выбранный файл не удалось прочитать. Сначала скопируйте его на это устройство, а затем выберите снова.",
    [UI_STR_GPU_DRIVER_ADD_FILE] = "Добавить из папки drivers",
    [UI_STR_GPU_DRIVER_CANCELLED] =
        "Файл не выбран. Если на этом устройстве не отображается окно выбора файлов, скопируйте zip-файл драйвера в папку drivers игры и используйте команду \"Добавить из папки drivers\": %s",
    [UI_STR_GPU_DRIVER_NOTE_LOST] =
        "Сбой драйвера Qualcomm. Добавьте драйвер Turnip сюда или скопируйте его zip-файл в папку drivers игры (%s). Он применится при следующем запуске.",
    [UI_STR_QUIT_GAME] = "Покинуть игру",
    [UI_STR_QUIT_GAME_CONFIRM] = "Покинуть игру?",
    [UI_STR_OPT_MOUSE_SPEED] = "Скорость камеры мыши",
    [UI_STR_OPT_MOUSE_RANGE] = "Диапазон камеры мыши",
    [UI_STR_OPT_MOUSE_RETURN] = "Камера отъезжает назад",
    [UI_STR_VAL_RANGE_NORMAL] = "Нормальный",
    [UI_STR_VAL_RANGE_FULL] = "Полный",
    [UI_STR_VAL_INSTANT] = "Мгновенный",
    [UI_STR_OPT_DOOR_FIX] = "Исправление двери восточного отражателя",
    [UI_STR_OPT_DOOR_FIX_NOTE] =
        "Держась за руки, Ико и Йорда больше не выскакивают сразу же обратно из дверного проема.",
    [UI_STR_OPT_YORDA_TRIPS] = "Йорда спотыкается",
    [UI_STR_OPT_YORDA_TRIPS_NOTE] =
        "Выкл: как в оригинале. Вкл: как после главных ворот — бегут держась за руки 3 секунды, затем Йорда падает.",
    [UI_STR_OPT_NATURAL_CHAINS] = "Правильные цепи",
    [UI_STR_OPT_NATURAL_CHAINS_NOTE] =
        "Цепь, которая обрушивается на Ико, сохраняет правильный размер звеньев на всем пути.",
    [UI_STR_OPT_SKIP_OPENING] = "Пропуск вступительной заставки",
    [UI_STR_OPT_SKIP_OPENING_NOTE] =
        "Игра начинается со стартового экрана, без логотипа Sony и вступительной сцены. Изменения вступят в силу при следующем запуске.",
    [UI_STR_OPT_SECOND_CARD] = "Вторая карта памяти",
    [UI_STR_OPT_SECOND_CARD_NOTE] =
        "Добавление второй карты памяти, содержащей ещё 10 слотов сохранения. Обе карты доступны на экранах сохранения и загрузки игры.",
    [UI_STR_OPT_SHADOWS_TOGETHER] = "Тени атакуют вместе",
    [UI_STR_OPT_SHADOWS_TOGETHER_NOTE] =
        "Выкл: как в оригинале, тени ждут своего хода. Вкл: несколько теней могут атаковать одновременно.",
    [UI_STR_OPT_AA] = "Сглаживание",
    [UI_STR_OPT_AA_NOTE] =
        "Сглаживает края. Суперсэмплинг рендерит в 4 раза (2x) или в 16 раз (4x) больше пикселей; снизьте значение, если счётчик кадров упадет до 30.",
    [UI_STR_OPT_DOWNSAMPLE] = "Понижение разрешения",
    [UI_STR_VAL_DOWNSAMPLE_BOX] = "К оригинальному размеру",
    [UI_STR_OPT_DOWNSAMPLE_NOTE] =
        "Рендерит в повышенном разрешении, затем сжимает до исходного. Нужен масштаб от 2x; не работает с ЭЛТ-фильтром или в окне.",
    [UI_STR_AA_OFF] = "Выкл",
    [UI_STR_AA_SSAA2] = "2x суперсемплинг",
    [UI_STR_AA_SSAA4] = "4x суперсемплинг",
    [UI_STR_AA_MSAA2] = NULL, /* empty in the CSV: English */
    [UI_STR_AA_MSAA4] = NULL, /* empty in the CSV: English */
    [UI_STR_AA_MSAA8] = NULL, /* empty in the CSV: English */
    [UI_STR_AA_UNAVAILABLE] = "(выкл: не доступно)",
    [UI_STR_EXTRAS_STEAM] = "Добавить в Steam",
    [UI_STR_STEAM_ADDED] = "Добавлено в Steam",
    [UI_STR_STEAM_ADDED_BODY] = "Запустите Steam и найдите ICO\nв вашей библиотеке.",
    [UI_STR_STEAM_EXISTS] = "Уже добавлено в вашу библиотеку Steam",
    [UI_STR_STEAM_RUNNING] = "Сперва закройте Steam",
    [UI_STR_STEAM_RUNNING_BODY] =
        "Затем попробуйте снова. На Steam Deck,\nиспользуйте Desktop mode",
    [UI_STR_STEAM_NOT_FOUND] = "Steam не найден",
    [UI_STR_STEAM_NOT_FOUND_BODY] = "Сперва установите Steam.",
    [UI_STR_STEAM_NO_USER] = "Не найден ни один аккаунт Steam.",
    [UI_STR_STEAM_NO_USER_BODY] = "Войдите в аккаунт Steam,\nзатем попробуйте снова.",
    [UI_STR_STEAM_FAILED] = "Не удалось добавить в Steam.",
    [UI_STR_STEAM_FAILED_BODY] =
        "Список ярлыков не может быть изменен.\nВ README можно узнать как добавить вручную.",
    [UI_STR_EXTRAS_EXPORT_TEXTURES] = "Экспорт текстур",
    [UI_STR_EXPORT_TEXTURES_STOP] = "Прекратить экспорт",
    [UI_STR_EXPORT_TEXTURES_NOTE] =
        "Для мододелов: сохраняет каждую текстуру под тем же именем что и в PCSX2 в папку textures.",
    [UI_STR_EXPORT_TEXTURES_PROGRESS] = "Экспорт текстур: %d из %d",
    [UI_STR_EXPORT_TEXTURES_DONE] = "Текстуры экспортированы",
    [UI_STR_EXPORT_TEXTURES_DONE_BODY] = "Сохранено %d текстур в \n%s",
    [UI_STR_EXPORT_TEXTURES_STOPPED] = "Экспорт остановлен",
    [UI_STR_EXPORT_TEXTURES_STOPPED_BODY] = "Остановлено после %d текстур",
    [UI_STR_EXPORT_TEXTURES_FAILED] = "Не удалось экспортировать текстуры",
    [UI_STR_EXPORT_TEXTURES_FAILED_BODY] = "Не удалось записать\n в папку %s",
    [UI_STR_EXTRAS_BACKUP] = "Создание резервной копии",
    [UI_STR_EXTRAS_RESTORE] = "Восстановление из резервной копии",
    [UI_STR_BACKUP_NOTE] =
        "Сохранение карт памяти, состояний, настроек и достижений в один ZIP-файл для переноса на другое устройство.",
    [UI_STR_RESTORE_NOTE] =
        "Восстановлений карт памяти, состояний, настроек и достижений из ZIP-файла. Игра после этого перезапустится.",
    [UI_STR_BACKUP_CHOOSING] = "Выберите где сохранить резервную копию",
    [UI_STR_BACKUP_PROGRESS] = "Сохранено %d из %d файлов",
    [UI_STR_RESTORE_AGAIN] = "Нажмите ещё раз для выбора файла резервной копии",
    [UI_STR_RESTORE_CONFIRM_TITLE] = "Восстановить из резервной копии?",
    [UI_STR_RESTORE_CONFIRM_BODY] =
        "Карта памяти, состояния, настройки и достижения заменятся резервной копией, а игра перезапустится.\nНажмите еще раз для её выбора.",
    [UI_STR_RESTORE_CHOOSING] = "Выберите резервную копию для восстановления.",
    [UI_STR_RESTORE_READING] = "Чтение резервной копии…",
    [UI_STR_RESTORE_PROGRESS] = "Восстановлено: %d из %d файлов",
    [UI_STR_RESTORE_THIS] = "Восстановить эту резервную копию",
    [UI_STR_RESTORE_ASK_NOTE] = "Создана в версии %s. Нажмите еще раз для восстановления.",
    [UI_STR_RESTORE_ASK_TITLE] = "Восстановить эту резервную копию?",
    [UI_STR_RESTORE_VERSION] = "Версия: %s",
    [UI_STR_RESTORE_SAVED] = "Сохранено: %s",
    [UI_STR_RESTORE_DISCS] = "Диски: %s",
    [UI_STR_RESTORE_OTHER_DISC] = "Создана во время игры с другого диска",
    [UI_STR_RESTORE_PRESS] = "Нажмите еще раз для восстановления",
    [UI_STR_BACKUP_DONE] = "Резервная копия создана",
    [UI_STR_BACKUP_DONE_BODY] = "Файлов сохранено: %d\nв %s",
    [UI_STR_BACKUP_FAILED] = "Не удалось создать резервную копию",
    [UI_STR_RESTORE_DONE] = "Данные восстанавливаются",
    [UI_STR_RESTORE_DONE_RESTART] = "Игра перезапускается, чтобы применить резервную копию.",
    [UI_STR_RESTORE_DONE_CLOSE] =
        "Игра закрывается. Запустите её снова, чтобы применить резервную копию.",
    [UI_STR_RESTORE_FAILED] = "Не удалось восстановить резервную копию",
    [UI_STR_BACKUP_WHY_BUSY] = "Не сейчас: идет сохранение. Повторите попытку через минуту.",
    [UI_STR_BACKUP_WHY_NOTHING] = "Пока нечего копировать.",
    [UI_STR_BACKUP_WHY_WRITE] =
        "Не удалось записать данные. Проверьте свободное место и повторите.",
    [UI_STR_BACKUP_WHY_READ] = "Не удалось прочитать файл.",
    [UI_STR_BACKUP_WHY_NOT_BACKUP] = "Этот файл не является резервной копией этой игры.",
    [UI_STR_BACKUP_WHY_NEWER] =
        "Копия создана в более новой версии. Обновите игру для восстановления.",
    [UI_STR_BACKUP_WHY_DAMAGED] = "Эта резервная копия повреждена.",
    [UI_STR_BACKUP_WHY_UNSAFE] = "Копия содержит файлы вне папок игры, поэтому она отклонена.",
    [UI_STR_BACKUP_WHY_TOO_BIG] = "Размер резервной копии превышает допустимый лимит игры.",
    [UI_STR_BACKUP_WHY_NO_DIALOG] = "Не удалось открыть окно выбора файла.",
    [UI_STR_BACKUP_WHY_NO_SPACE] = "На устройстве недостаточно свободного места.",
    [UI_STR_VAL_SMOOTH] = "Плавное",
    [UI_STR_OPT_SHOW_FPS] = "Счётчик кадров",
    [UI_STR_EFFECT_MOTION_BLUR_NOTE] =
        "«Оригинальный» — след движется с кадрами игры. «Плавный» — след движется каждым выводимым кадром, сохраняя длину шлейфа.",
    [UI_STR_LANG_KO] = NULL, /* empty in the CSV: English */
    [UI_STR_LANG_ZH] = NULL, /* empty in the CSV: English */
    [UI_STR_SECTION_TOUCH] = "Сенсорное управление",
    [UI_STR_OPT_TOUCH_EDIT] = "Редактировать расположение",
    [UI_STR_OPT_TOUCH_SNAP] = "Привязка к сетке",
    [UI_STR_OPT_TOUCH_GRID] = "Размер сетки",
    [UI_STR_VAL_MM] = "%d мм",
    [UI_STR_TOUCH_RESET] = "Сбросить расположение",
    [UI_STR_TOUCH_RESET_ALL] = "Сбросить всё",
    [UI_STR_TOUCH_EDIT_NOTE] = "Переместите и измените размер кнопок на экране. Готово сохраняет.",
    [UI_STR_TOUCH_EDIT_LOCKED] = "Включите сенсорное управление чтобы редактировать.",
    [UI_STR_TED_DONE] = "Готово",
    [UI_STR_TED_UNDO] = "Отменить",
    [UI_STR_TED_RESET] = "Сброс",
    [UI_STR_TED_SNAP] = "Привязка",
    [UI_STR_TED_GRID] = "Сетка",
    [UI_STR_TED_SIZE] = "Размер",
    [UI_STR_TED_OPACITY] = "Прозрачность",
    [UI_STR_TED_ALL] = "Все",
    [UI_STR_TED_THIS_SCREEN] = "Этот экран",
    [UI_STR_TED_ALL_SCREENS] = "Все экраны",
    [UI_STR_TED_CANCEL] = "Отмена",
    [UI_STR_TED_HIDDEN] = "Скрытый",
    [UI_STR_TED_OFF] = "Выкл",
    [UI_STR_TED_STICK] = "Прикрепить",
    [UI_STR_TED_LOOK] = "Зона обзора",
    [UI_STR_TED_HINT] =
        "Нажмите кнопку, чтобы выбрать. Перетащите, чтобы переместить. Сведите пальцы, чтобы изменить размер.",
    [UI_STR_TED_OVERLAP] = "Перекрывающиеся кнопки: побеждает та, которая отрисуется первой.",
    [UI_STR_TED_COVERED] = "Кнопка не может перекрывать середину другой.",
    [UI_STR_ISO_NEED_SPACE] =
        "Для этого образа нужно %llu.%llu ГБ свободного места на диске %s; %llu.%llu ГБ свободно.\nОсвободите немного места и запустите игру заново.",
    [UI_STR_ISO_COPY_FAILED] =
        "Образ диска не может быть скопирован в %s.\nПроверьте что как минимум %llu.%llu ГБ свободно и файл на своём месте, затем запустите игру заново. Подробности в логах.",
    [UI_STR_SECTION_CHAINS] = "Цепи",
    [UI_STR_SECTION_SHADOWS] = "Тени",
    [UI_STR_SECTION_CUTSCENES] = "Внутриигровые ролики",
    [UI_STR_OPT_VAR_TOUGHNESS] = "Сила теней",
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE] =
        "Американская версия: Сила теней соответствует NTSC диску и не возрастает по мере прохождения.",
    [UI_STR_VAL_VAR_AMERICAN] = "Американская",
    [UI_STR_VAL_VAR_NOT_TOUGHER] = "Не возрастает",
    [UI_STR_OPT_VAR_ONE_HIT] = "Один удар за взмах",
    [UI_STR_OPT_VAR_ONE_HIT_NOTE] =
        "Каждый взмах оружия Ико может нанести урон тени только один раз.",
    [UI_STR_OPT_VAR_NEVER_DODGE] = "Тени никогда не уклоняются",
    [UI_STR_OPT_VAR_NEVER_DODGE_NOTE] = "Тени никогда не уклоняются от замахов Ико.",
    [UI_STR_OPT_VAR_AGGRESSION] = "Агрессивность теней",
    [UI_STR_VAL_VAR_AGG_OWN] = "Оригинальная",
    [UI_STR_VAL_VAR_AGG_BOLD_PATIENT] = "Смелые, терпеливые",
    [UI_STR_VAL_VAR_AGG_BOLD_QUICK] = "Смелые, быстрые",
    [UI_STR_VAL_VAR_AGG_WARY_PATIENT] = "Осторожные, терпеливые",
    [UI_STR_VAL_VAR_AGG_WARY_QUICK] = "Осторожные, быстрые",
    [UI_STR_OPT_VAR_AGGRESSION_NOTE] =
        "Как сражаются Тени: смело или осторожно, терпеливо или быстро. Каждая Тень сохраняет свои привычки.",
    [UI_STR_OPT_VAR_NO_HINTS] = "Без подсказок",
    [UI_STR_OPT_VAR_NO_HINTS_NOTE] =
        "Йорда не даёт никаких подсказок о том, куда идти, как в североамериканской версии диска.",
    [UI_STR_OPT_VAR_BARRIER] = "Барьер Королевы",
    [UI_STR_VAL_VAR_HITS_5] = "5 ударов",
    [UI_STR_VAL_VAR_HITS_7] = "7 ударов",
    [UI_STR_OPT_VAR_BARRIER_NOTE] = "Сколько ударов нужно, чтобы пробить барьер Королевы?",
    [UI_STR_OPT_VAR_NO_LOOK] = "Отключить вращение камерой во время кат-сцен",
    [UI_STR_OPT_VAR_NO_LOOK_NOTE] =
        "Правый стик больше не позволяет вращать камерой во время кат-сцен. Достижения не отключаются.",
    [UI_STR_OPT_VAR_IGNORE_CAMS] = "Игнорировать ракурс камеры во время кат-сцен",
    [UI_STR_OPT_VAR_IGNORE_CAMS_NOTE] =
        "В кат-сценах могут отображаться ошибки; игра может показывать места, которые она никогда не планировала показывать. Отключает достижения.",
    [UI_STR_OPT_VAR_DEBUG_MENU] = "Отладочное меню",
    [UI_STR_OPT_VAR_DEBUG_MENU_NOTE] = "Собственное отладочное меню игры. Отключает достижения.",
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE_DEMO] =
        "Тени отличаются от NTSC-версии. Сложность не возрастает по мере прохождения.",
    [UI_STR_OPT_VAR_NO_HINTS_NOTE_2001] =
        "В этой версии игры нет никаких подсказок, поэтому ничего не меняется.",
    [UI_STR_OPT_VAR_NO_LOOK_NOTE_2001] =
        "В этой версии игры отсутствует возможность вращения камерой в кат-сценах, поэтому это ничего не меняет. Достижения не отключаются.",
    [UI_STR_GPU_HANG_TURNIP] =
        "В случае с собственным драйвером Qualcomm для этого устройства может помочь пакет драйверов Turnip: добавьте его в разделе «Настройки» > «Графический драйвер» > «Добавить драйвер». Он будет использоваться со следующего запуска.",
    [UI_STR_STATES] = "Сохранить состояние",
    [UI_STR_STATES_SLOT] = "Слот %d",
    [UI_STR_STATES_EMPTY] = "Пусто",
    [UI_STR_STATES_ACT_SAVE] = "Сохранить",
    [UI_STR_STATES_ACT_LOAD] = "Загрузить",
    [UI_STR_STATES_ACT_DELETE] = "Удалить",
    [UI_STR_STATES_CONFIRM] = "Нажмите еще раз для %s",
    [UI_STR_STATES_SAVED] = "Состояние сохранено в слот %d",
    [UI_STR_STATES_LOADED] = "Состояние загружено из слота %d",
    [UI_STR_STATES_DELETED] = "Слот %d очищен",
    [UI_STR_STATES_NOTE] =
        "Состояние относится к этому диску. Более поздние версии также могут его загрузить. Кнопки Влево и Вправо выбирают действие.",
    [UI_STR_STATES_PAUSE_FIRST] = "Приостановите игру для сохранения состояния",
    [UI_STR_STATES_REFUSED_BUILD] = "Сохранено в другой версии игры",
    [UI_STR_STATES_REFUSED_DISC] = "Сохранено в другом диске",
    [UI_STR_STATES_REFUSED_BUSY] = "Не сейчас: игра загружается или сохраняется",
    [UI_STR_STATES_REFUSED_CHECK] = "Состояние не удалось восстановить; игра продолжается.",
    [UI_STR_STATES_OFF] = "В этой сборке функция сохранения состояний отключена.",
    [UI_STR_STATES_TITLE_HINT] = "Сохранение выполняется из меню паузы.",
    [UI_STR_STATES_SAVE_FAILED] = "Состояние не удалось сохранить",
    [UI_STR_STATES_XB_OLD] =
        "Это состояние создано в версии %s,\nдо появления функции переноса состояний\nв новые версии.\nСохранения с карты памяти по-прежнему работают",
    [UI_STR_STATES_XB_CODE] =
        "Это состояние создано в версии %s.\nВерсия %s изменила этот участок игры.\nСохранения с карты памяти по-прежнему работают.",
    [UI_STR_STATES_XB_DATA] =
        "Это сохранение создано в версии %s.\nВерсия %s изменила способ хранения прогресса в памяти.\nСохранения с карты памяти по-прежнему работают.",
    [UI_STR_STATES_XB_PINNED] =
        "Это сохранение создано в версии %s.\nи могут использоваться только в этой версии.\nСохранения с карты памяти по-прежнему работают.",
    [UI_STR_OPT_EFFECT_GLOW_SMOOTH] = "Свечение между кадрами",
    /* longer than a note holds (two lines, 255 bytes): English until shortened */
    [UI_STR_EFFECT_GLOW_SMOOTH_NOTE] = NULL,
    [UI_STR_EFFECT_GLOW_SMOOTH_LOCKED] =
        "Имеет значение только при частоте кадров выше оригинальной, при включенном эффекте свечения.",
    [UI_STR_OPT_EFFECT_MOTION_BLUR_STRENGTH] = "Интенсивность размытия движения",
    [UI_STR_EFFECT_MOTION_BLUR_STRENGTH_NOTE] =
        "Более низкие значения приводят к более быстрому исчезновению следа; 100 — как на PS2.",
    [UI_STR_SECTION_UNUSED] = "Неиспользованные материалы",
    [UI_STR_UNUSED_ARENA] = "Тестовая комната: Арена",
    [UI_STR_UNUSED_ARENA_NOTE] =
        "Комната разработчиков для тестов сражения с Тенями. У неё нет выхода: выходите, нажав «Старт», а затем «Конец игры».",
    [UI_STR_UNUSED_CLIMB] = "Тестовая комната: Подъём",
    [UI_STR_UNUSED_CLIMB_NOTE] =
        "Комната разработчиков для тестов карабкания и ящиков. Для выхода нажмите «Старт», а затем «Конец игры».",
    [UI_STR_UNUSED_MOVIE] = "Развлекательный ролик (в разрешении 576p)",
    [UI_STR_UNUSED_MOVIE_NOTE] =
        "Вторая копия ролика из главного меню (европейская ТВ-версия, которая никогда не транслировалась).",
    [UI_STR_UNUSED_ART] = "Ранние арты",
    [UI_STR_UNUSED_ART_NOTE] =
        "Картинки титульного экрана ранней демоверсии, оставшиеся на диске и никогда не показанные.",
    [UI_STR_UNUSED_ART_VER] = NULL,        /* newer than the CSV: English */
    [UI_STR_UNUSED_ART_START] = NULL,      /* newer than the CSV: English */
    [UI_STR_UNUSED_ART_COPYRIGHT] = NULL,  /* newer than the CSV: English */
    [UI_STR_STATES_REFUSED_UNUSED] = NULL, /* newer than the CSV: English */
    [UI_STR_LANG_RU_BOBTTZ] = "Русский (bob-ttz)",
    [UI_STR_LANG_RU_COBRA838] = "Русский (cobra838)",
    [UI_STR_LANG_PT_BR] = "Português (Brasil) (ichagas7)",
    /* ---- new since v0.10.2: English until translated (bob-ttz translated most of them, pull request 213) ---- */
    /* Written by the maintainer, please check: UI_STR_NEWGAME_START, UI_STR_NEWGAME_START_SCREEN (above). */
    [UI_STR_VAL_ALWAYS_SCENES] =
        "Всегда, только кнопка Start в кат-сценах",            /* "Always, Start only in scenes" */
    [UI_STR_OPT_UPSCALE] = "Масштабирование",                  /* "Upscaling" */
    [UI_STR_VAL_UPSCALE_FSR1] = NULL,                          /* "FSR 1.0" */
    [UI_STR_VAL_UPSCALE_FSR3] = NULL,                          /* "FSR 3.1" */
    [UI_STR_OPT_UPSCALE_QUALITY] = "Качество масштабирования", /* "Upscaling quality" */
    [UI_STR_VAL_UPSCALE_Q_NATIVE] = "Нативное",                /* "Native AA" */
    [UI_STR_VAL_UPSCALE_Q_QUALITY] = "Качество",               /* "Quality" */
    [UI_STR_VAL_UPSCALE_Q_BALANCED] = "Баланс",                /* "Balanced" */
    [UI_STR_VAL_UPSCALE_Q_PERFORMANCE] = "Производительность", /* "Performance" */
    [UI_STR_OPT_UPSCALE_SHARPNESS] = "Резкость",               /* "Sharpness" */
    /* "FSR (AMD) sharpens a picture drawn smaller than the screen. Not with the CRT filter or at Window. 3.1: no Downsampling; anti-aliasing off." */
    [UI_STR_OPT_UPSCALE_NOTE] =
        "FSR (AMD) увеличивает резкость картинки. Не работает с ЭЛТ-фильтром или в окне. 3.1: без понижения разрешения, отключает сглаживание.",
    [UI_STR_AA_FSR3] = " (выкл: FSR 3.1)",                  /* " (off: FSR 3.1)" */
    [UI_STR_EXTRAS_DESKTOP] = "Добавить в меню приложений", /* "Add to the applications menu" */
    [UI_STR_DESKTOP_ADDED] = "Добавлено в меню",            /* "Added to the menu" */
    [UI_STR_DESKTOP_ADDED_BODY] =
        "Игра теперь в вашем\nменю приложений", /* "The game is in your\napplications menu." */
    [UI_STR_DESKTOP_FAILED] = "Не удалось добавить в меню", /* "Could not add to the menu" */
    /* "The menu entry could not be\nwritten to your user folder." */
    [UI_STR_DESKTOP_FAILED_BODY] = "Не удалось записать в пользовательскую папку",
    [UI_STR_SECTION_COMBAT] = "Сражения",                /* "Combat" */
    [UI_STR_OPT_VAR_AUTO_GUARD] = "Автоматический блок", /* "Automatic guard" */
    /* "Off: Ico no longer blocks a Shadow’s attack from the front; it lands as an attack from behind does." */
    [UI_STR_OPT_VAR_AUTO_GUARD_NOTE] = "Выкл: Ико больше не блокирует автоматически атаки спереди.",
    [UI_STR_OPT_VAR_ATTACK_TURN] = "Разворот к теням", /* "Turn to face shadows" */
    /* "Off: Ico swings straight ahead instead of turning toward the nearest Shadow; the swing’s reach is unchanged." */
    [UI_STR_OPT_VAR_ATTACK_TURN_NOTE] =
        "Выкл: Ико делает удар перед собой, а не автоматически разворачивается к ближайшей Тени.",
    [UI_STR_OPT_VAR_SHADOWS_WAIT_DOWN] =
        "Тени ждут пока Ико встанет", /* "Shadows wait while Ico is down" */
    /* "Off: the Shadows no longer hold back while Ico is knocked down, and their swings land while he is on the ground and getting up." */
    [UI_STR_OPT_VAR_SHADOWS_WAIT_DOWN_NOTE] =
        "Выкл: Тени больше не выжидают, когда Ико сбит с ног, и бьют по нему пока он поднимается.",
    [UI_STR_OPT_VAR_SWORD_COLOUR] = "Цвет светового меча", /* "Light sword colour" */
    /* "Red: the light sword leaves a red trail, as its unused twin in the game does; nothing else changes. From the next room." */
    [UI_STR_OPT_VAR_SWORD_COLOUR_NOTE] =
        "Красный: световой меч оставляет красный след, как и его неиспользуемый аналог в игре; больше ничего не меняется. Со следующей комнаты.",
    [UI_STR_OPT_VAR_WEAPON] = "Палка", /* "Stick" */
    /* "Insect net: each stick is the game’s unused insect net; it cannot be swung or lit and never hurts a Shadow. From the next room." */
    [UI_STR_OPT_VAR_WEAPON_NOTE] =
        "Сачок: каждая палка в игре превращается в сачок. Его нельзя использовать как оружие или поджигать. Со следующей комнаты.",
    [UI_STR_VAL_VAR_INSECT_NET] = "Сачок",                 /* "Insect net" */
    [UI_STR_VAL_VAR_THIRD_JOURNEY] = "Третье путешествие", /* "Third journey" */
    /* "Shadows as tough as on a third playthrough, which the game never reaches (twice the first journey’s)." */
    [UI_STR_OPT_VAR_TOUGHNESS_NOTE_THIRD] =
        "Сила теней как на 3-м прохождении, которого в игре нет (вдвое сильнее 1-го)",
    [UI_STR_OPT_VAR_PEACEFUL] = "Мирные тени", /* "Peaceful shadows" */
    /* "On: Shadows stay where they appear and never go after Ico or Yorda." */
    [UI_STR_OPT_VAR_PEACEFUL_NOTE] = "Вкл: Тени стоят и не пытаются напасть на Ико или Йорду.",
    [UI_STR_OPT_VAR_CHAIN_SPEED] = "Скорость раскачивания цепи", /* "Chain swing speed" */
    /* "How fast a chain swings when Ico hangs on it and swings it. 1 is the slowest, 10 the fastest, 4 the game’s own. Achievements stay on." */
    [UI_STR_OPT_VAR_CHAIN_SPEED_NOTE] =
        "Сила раскачивания цепи под Ико. 1 — самое медленное, 10 — самое быстрое, 4 — стандартное значение. Достижения не отключаются.",
    [UI_STR_OPT_VAR_CHAIN_DAMPING] = "Замедление раскачивания цепи", /* "Chain swing slowdown" */
    /* "How quickly a swing dies down while Ico is not swinging the chain. 1 is the slowest, 10 the quickest, 4 the game’s own. Achievements stay on." */
    [UI_STR_OPT_VAR_CHAIN_DAMPING_NOTE] =
        "Скорость затухания раскачивания цепи. 1 — самое медленное, 10 — самое быстрое, 4 — стандартное значение. Достижения не отключаются.",
    [UI_STR_VAL_VAR_CHAIN_ORIGINAL] = "4 (исходное)",     /* "4 (original)" */
    [UI_STR_OPT_FREE_MOVEMENT] = "Свободное перемещение", /* "Free movement" */
    /* the English changed; his words before: "Нажмите L2 чтобы взлететь. Левый стик управляет движением, правый перемещением вверх/вниз. L3 чтобы спуститься. Отключает достижения." */
    /* "Press L2 to fly Ico with the sticks, L3 to set him down. While on, it takes L3: Look at Yorda waits until you turn it off. Switches achievements off." */
    [UI_STR_OPT_FREE_MOVEMENT_NOTE] = NULL,
    [UI_STR_REMAP_ASK_HINT] = "Попросить у Йорды подсказку", /* "Ask Yorda for a hint" */
    /* ---- new since v0.11.2: English until translated (bob-ttz translated most of them, pull request 213) ---- */
    /* longer than a note holds (two lines): English until shortened: UI_STR_DIFF_HARD_NOTE (304 bytes, three lines) */
    [UI_STR_DIFF] = "Уровень сложности", /* "Difficulty" */
    /* "Sets the Shadows, the rescue time and the rules for this new journey. The save keeps the choice." */
    [UI_STR_DIFF_NOTE] =
        "Устанавливает Теней, время на спасениее и правила нового путешествия. Настройки сохраняются в файле сохранения.",
    [UI_STR_DIFF_EASY] = "Легкий",             /* "Easy" */
    [UI_STR_DIFF_NORMAL] = "Средний",          /* "Normal" */
    [UI_STR_DIFF_HARD] = "Тяжёлый",            /* "Hard" */
    [UI_STR_DIFF_CUSTOM] = "Пользовательский", /* "Custom" */
    /* "Slower, gentler Shadows that never take Yorda and never dodge, and more time to rescue her." */
    [UI_STR_DIFF_EASY_NOTE] =
        "Тени медленнее, не уворачиваются, не уносят Йорду, а время на её спасение увеличено.",
    [UI_STR_DIFF_NORMAL_NOTE] = "Как задумано разработчиками", /* "The game as it shipped." */
    /* "Faster, tougher Shadows that attack together, no automatic guard, less time to rescue Yorda, game over after 3 knock-downs in a room." */
    [UI_STR_DIFF_HARD_NOTE] = NULL,
    [UI_STR_DIFF_CUSTOM_NOTE] =
        "Ваши собственные правила. Изменяйте настройки в разделе «Кастомизация».", /* "Your own rules. Change every row under Customize." */
    [UI_STR_DIFF_CUSTOMIZE] = "Кастомизация", /* "Customize" */
    /* "Change each rule on its own. A mix that matches no preset shows as Custom." */
    [UI_STR_DIFF_CUSTOMIZE_NOTE] =
        "Меняйте каждое правило отдельно. Своя комбинация настроек отображается как «Пользовательский».",
    [UI_STR_DIFF_RULES] = "Правила",        /* "Rules" */
    [UI_STR_DIFF_NO_SHADOWS] = "Без Теней", /* "No Shadows" */
    /* "On: Shadows never appear. Some story moments are lost or play differently without them." */
    [UI_STR_DIFF_NO_SHADOWS_NOTE] =
        "Вкл: Тени никогда не появляются. Некоторые сюжетные моменты теряются или воспринимаются иначе без них.",
    [UI_STR_DIFF_KNOCK_LIMIT] = "Лимит сбивания с ног", /* "Knock-down limit" */
    /* "A game over once Ico has been knocked down this many times. Off sets no limit." */
    [UI_STR_DIFF_KNOCK_LIMIT_NOTE] = "Игра завершается, как только Ико сбивают с ног столько раз.",
    [UI_STR_DIFF_KNOCK_SCOPE] = "Счётчик сбиваний с ног", /* "Knock-downs count" */
    /* "Counts knock-downs in each room (starting again on entering one) or across the whole journey. Does nothing while the limit is Off." */
    [UI_STR_DIFF_KNOCK_SCOPE_NOTE] =
        "Счётчик относится к каждой комнате отдельно (сбрасывается при заходе в комнату) или ко всему путешествию",
    [UI_STR_DIFF_SCOPE_ROOM] = "Каждая комната",     /* "Each room" */
    [UI_STR_DIFF_SCOPE_JOURNEY] = "Всё путешествие", /* "Whole journey" */
    [UI_STR_DIFF_PERMADEATH] = "Режим одной смерти", /* "Permadeath" */
    /* "On: any game over ends this journey. There is no Continue, and the save can no longer be loaded." */
    [UI_STR_DIFF_PERMADEATH_NOTE] =
        "Вкл: любая смерть завершает путешествие. Сохранение невозможно больше загрузить",
    [UI_STR_DIFF_LOCKED_NOTE] =
        "Выбирается при начале путешествия",                   /* "Chosen when the journey began" */
    [UI_STR_DIFF_LINE] = "Уровень сложности",                  /* "Difficulty" */
    [UI_STR_DIFF_LINK] = "Уровень сложности",                  /* "Difficulty" */
    [UI_STR_DIFF_TOAST_ENDED] = "Это путешествие завершилось", /* "This journey has ended." */
    /* "Save states cannot be loaded on a Permadeath journey." */
    [UI_STR_DIFF_STATES_LOCKED] =
        "В режиме одной смерти невозможно\nзагрузить сохранённое состояние.",
    [UI_STR_DIFF_WORD_PERMADEATH] = "Режим одной смерти", /* "Permadeath" */
    /* "Save states cannot be made on a Permadeath journey." */
    [UI_STR_DIFF_STATES_SAVE_LOCKED] = "В режиме одной смерти невозможно сохранить состояние",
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
    /* "The controller's light follows the game: Yorda, a hit, a save, a game over.
        Off: the game leaves the light alone." */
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
    [UI_STR_RA_ABOUT] = NULL, /* "Earn the European disc's RetroAchievements on your account as you play. Casual mode only: no hardcore, no leaderboards. Nothing is sent to RetroAchievements until you sign in." */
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
