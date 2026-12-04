# Лабораторная работа №4: Длинные работы в workqueue

## Описание

Модуль ядра Linux, демонстрирующий механизм **workqueue** для отложенного
выполнения длительных работ в контексте ядра.

При загрузке модуль:
- создаёт собственную очередь работ с параллелизмом `max_active = 2`;
- ставит в очередь 5 работ со случайным числом этапов (от 3 до 6);
- немедленно возвращает управление (не ждёт выполнения работ).

Каждая работа имитирует длительный процесс из нескольких последовательных
этапов. Один этап длится 1 секунду и реализован через `msleep()`, что
позволяет потоку спать, а не занимать процессор.

При выгрузке модуль:
- выставляет флаг остановки;
- для каждой работы вызывает `cancel_work_sync()`, что отменяет ещё не
  запущенные работы и дожидается завершения уже выполняющихся;
- выводит финальный статус каждой работы (завершена / отменена);
- уничтожает очередь через `destroy_workqueue()`.

## Требования

- Linux с установленными заголовками текущего ядра;
- `gcc`, `make`;
- права `root` для загрузки/выгрузки модуля.

Установка зависимостей (Debian/Ubuntu):

```bash
sudo apt install build-essential linux-headers-$(uname -r)
```

## Состав

```
.
├── tsulab.c     — исходный код модуля
├── Makefile     — сборка модуля
└── README.md    — этот файл
```

## Сборка

```bash
make clean
make
```

В каталоге появится `tsulab.ko`.

Проверить метаданные модуля:

```bash
modinfo tsulab.ko
```

Ожидаемо:

```
license:        GPL
description:    Long works in workqueue demo
author:         SVYATOSLAV
```

## Использование

### Загрузка

```bash
sudo dmesg -C              # очистить лог ядра (чтобы видеть только свои сообщения)
sudo insmod tsulab.ko
echo "exit=$?"             # должно быть 0
```

`insmod` должен вернуться **мгновенно**, не дожидаясь завершения работ.

### Наблюдение за выполнением

В отдельном терминале:

```bash
sudo dmesg -w | grep tsulab
```

или через `-T` с метками времени:

```bash
sudo dmesg -wT | grep tsulab
```

В логе будут появляться строки вида:

```
tsulab: queued work 0, stages=5
tsulab: work 0: stage 1/5
tsulab: work 1: stage 1/3
...
tsulab: work 0: stage 2/5
...
tsulab: work 0 completed (5/5)
```

Одновременно выполняются не более 2 работ (ограничение `max_active`).

### Выгрузка

```bash
sudo rmmod tsulab
```

В логе появится финальный отчёт по каждой работе:

```
tsulab: unloading; stopping works
tsulab: final work 0: completed 5/5
tsulab: final work 1: completed 3/3
tsulab: final work 2: cancelled/stopped 1/6
tsulab: final work 3: cancelled/stopped 0/4
tsulab: final work 4: cancelled/stopped 0/3
tsulab: unloaded
```

## Проверка работы

### 1. Модуль загружается

```bash
lsmod | grep tsulab
```

Должна быть строка `tsulab   ...   0`.

### 2. Загрузка не блокируется

```bash
time sudo insmod tsulab.ko
```

`real` — меньше 1 секунды.

### 3. Работы идут в фоне

После `insmod` shell вернулся, а в `dmesg` продолжают появляться строки
`work N: stage X/Y`. Это доказывает, что `module_init` не ждёт работы.

### 4. Этапы идут по 1 секунде

```bash
sudo dmesg -T | grep tsulab | tail -n 20
```

Разница во времени между `stage 1/N` и `stage 2/N` одной работы — ~1 секунда.

### 5. CPU не загружен

```bash
top
```

`%Cpu(s)` близко к 0. Если 100% — использован busy-loop вместо `msleep`.

### 6. Параллелизм ограничен

В логе одновременно активны не более 2 разных `work id`. Как только одна
работа завершается, стартует следующая.

### 7. Выгрузка быстрая и корректная

Выгрузить модуль, пока работы ещё идут:

```bash
sudo rmmod tsulab
```

- `rmmod` завершается за доли секунды (максимум ~1 сек — пока работающий
  handler дойдёт до проверки флага);
- в `dmesg` есть `final work` для **всех 5** работ;
- есть `unloaded`;
- **нет** `WARNING` / `BUG` / `Oops` / `Call Trace`.

### 8. После выгрузки — чисто

```bash
lsmod | grep tsulab                    # пусто
sudo dmesg | grep tsulab | tail -n 3   # последняя строка — "unloaded"
```

После `unloaded` не должно быть ни одной строки с `tsulab:`.

### 9. Повторная загрузка работает

```bash
sudo insmod tsulab.ko && sudo rmmod tsulab
sudo insmod tsulab.ko && sudo rmmod tsulab
```

Оба цикла — без ошибок. Работы при повторной загрузке стартуют заново
(счётчик `stop_all` сбрасывается в `tsulab_init`).

## Устройство кода

### Ключевые структуры и объекты

- `struct work_struct` — встроенное в ядро описание работы.
- `struct lab_work` — обёртка, содержащая `work_struct` + пользовательские
  поля (`id`, `stages`, `completed`).
- `struct workqueue_struct *tsulab_wq` — собственная очередь работ.

### Ключевые вызовы

- `alloc_workqueue("tsulab_wq", WQ_UNBOUND, MAX_ACTIVE)` — создание
  очереди с `max_active = 2`. `WQ_UNBOUND` — очередь не привязана к CPU,
  оптимально для спящих работ.
- `INIT_WORK(&item->work, handler)` — связывание структуры работы с
  функцией-обработчиком.
- `queue_work(tsulab_wq, &item->work)` — постановка в очередь. Только
  регистрирует работу, не блокирует вызывающего.
- `container_of(work, struct lab_work, work)` — получение указателя на
  обёртку по указателю на встроенное поле.
- `msleep(1000)` — сон на 1 секунду, не занимает CPU.
- `atomic_read/set(&stop_all)` — флаг остановки, общий для всех handler'ов.
- `cancel_work_sync(&item->work)` — отмена + ожидание завершения.
- `destroy_workqueue(tsulab_wq)` — уничтожение очереди.

### Почему это безопасно

- `items[]` — статический массив в модуле, память живёт, пока модуль
  загружен.
- `cancel_work_sync` при выгрузке гарантирует, что ни один handler не
  работает на момент освобождения ресурсов. Обращений к освобождённой
  памяти нет.
- `atomic_set(&stop_all, 0)` в `tsulab_init` сбрасывает флаг при повторной
  загрузке.

### Почему `cancel_work_sync`, а не `flush_workqueue`

`flush_workqueue` дожидается **выполнения** всех работ, но не отменяет их.
Для 5 работ по 6 этапов по 1 секунде это до 30 секунд ожидания при
выгрузке. `cancel_work_sync` отменяет ещё не запущенные и прерывает
(через флаг `stop_all`) выполняющиеся на следующей итерации. Выгрузка
занимает не более ~1 секунды на работающую работу.

## Параметры модуля

| Параметр     | Значение | Что означает                                    |
|--------------|----------|-------------------------------------------------|
| `NR_WORKS`   | 5        | число работ, поставленных при загрузке          |
| `MAX_ACTIVE` | 2        | одновременно выполняемых работ в очереди        |
| `MIN_STAGES` | 3        | минимальное число этапов в работе               |
| `MAX_STAGES` | 6        | максимальное число этапов в работе              |

## Устранение неполадок

| Симптом                                              | Причина / решение                                       |
|------------------------------------------------------|---------------------------------------------------------|
| `insmod: ERROR: could not insert module: File exists`| модуль уже загружен → `sudo rmmod tsulab`, затем `insmod` |
| `insmod: ERROR: ... Unknown symbol in module`        | нет `MODULE_LICENSE("GPL")` или модуль собран под другое ядро → `make clean && make` |
| `insmod: ERROR: ... Operation not permitted`         | Secure Boot блокирует неподписанный модуль → подписать или отключить Secure Boot |
| `WARNING: modpost: missing MODULE_DESCRIPTION()`     | нет `MODULE_DESCRIPTION("...")` в `tsulab.c` → добавить |
| `warning: the compiler differs...`                   | ложное срабатывание (версии gcc одинаковые) → игнорировать |
| `warning: pahole version differs`                    | не установлен `pahole` → не влияет на работу, можно `sudo apt install dwarves` |
| `Skipping BTF generation ... vmlinux`                | нет `vmlinux` с отладкой → не влияет, игнорировать       |
| `insmod` висит 15–30 секунд                          | кто-то ждёт работы в `tsulab_init` → убедиться, что нет `flush_workqueue` в init |
| `rmmod` висит дольше 2 секунд                        | `stop_all` не выставляется или handler не проверяет флаг |
| после `rmmod` в dmesg `WARNING: ... workqueue`       | работа осталась в очереди → проверить `cancel_work_sync` |
| повторная загрузка сразу отменяет работы             | не сброшен `stop_all` в `tsulab_init`                    |
| CPU 100% на одном ядре                               | busy-loop вместо `msleep`                                |
