# SDR
Учебная практика "SDR" 2026-2027г.

Студент 3 курса Петров Т.И. группы ИКС-431

## Общая информация и инструкция по установке

### Папка reports
- Отчёт по проделанным работам

### Папка third_party
- Cабмодули на используемые библиотеки

### Папка dev

- `main.cpp` — разбор командной строки и запуск выбранного режима.
- `radio.cpp` — подключение PlutoSDR и работа с потоками TX/RX.
- `dsp.cpp` — модуляция, обработка I/Q и выгрузка символов.
- `monitor.cpp` и `gui.cpp` — подготовка данных для графиков и панель управления.
- `run.sh` — сборка проекта. `plots.py` — дополнительный анализ записей на Python.

### Установка и сборка

    git clone --recurse-submodules https://github.com/Gmmba/SDR.git
    cd SDR
    sudo apt install build-essential cmake libsoapysdr-dev libglfw3-dev libgl-dev
    sh project/run.sh
    cd project/build
    ./main

### Консольный запуск и обработка записи

    cd project/build
    ./main Rx --freq 1
    ./main Tx --freq 1 qpsk
    ./main Tx --freq 1 --pattern
    ./main --offline rxdata.pcm
    python3 ../plots.py rxdata.pcm

#### Сборка с GUI из корня репозитория

    ./build/main
    ./build/main --gui
    ./build/main Rx --freq 1 --gui
    ./build/main Tx --freq 1 qpsk --gui 
