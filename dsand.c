/*
 * DSand - A lightweight C wrapper for Bubblewrap
 * Copyright (C) 2026 DalvSync
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <stdbool.h>

// Структура для безпечного керування динамічним масивом аргументів
typedef struct {
    char **args;
    size_t count;
    size_t capacity;
} ArgArray;

// Ініціалізація масиву
void init_args(ArgArray *arr) {
    arr->capacity = 16;
    arr->count = 0;
    arr->args = malloc(sizeof(char *) * arr->capacity);
    if (!arr->args) {
        perror("Помилка виділення пам'яті (init_args)");
        exit(EXIT_FAILURE);
    }
}

// Безпечне додавання аргументу в кінець масиву
void add_arg(ArgArray *arr, const char *arg) {
    if (arr->count + 1 >= arr->capacity) { // +1 для замикаючого NULL
        arr->capacity *= 2;
        char **new_args = realloc(arr->args, sizeof(char *) * arr->capacity);
        if (!new_args) {
            perror("Помилка перерозподілу пам'яті (add_arg)");
            exit(EXIT_FAILURE);
        }
        arr->args = new_args;
    }
    arr->args[arr->count++] = strdup(arg);
    if (!arr->args[arr->count - 1]) {
        perror("Помилка виділення пам'яті (strdup)");
        exit(EXIT_FAILURE);
    }
    arr->args[arr->count] = NULL;
}

// Звільнення виділеної пам'яті (на випадок помилок до execvp)
void free_args(ArgArray *arr) {
    for (size_t i = 0; i < arr->count; i++) {
        free(arr->args[i]);
    }
    free(arr->args);
}

// Додавання базової директорії в read-only режимі.
// Використовуємо --ro-bind-try, щоб bwrap просто проігнорував папку, якщо її немає (напр. /lib64)
void add_base_dir(ArgArray *arr, const char *path) {
    add_arg(arr, "--ro-bind-try");
    add_arg(arr, path);
    add_arg(arr, path);
}

int main(int argc, char *argv[]) {
    ArgArray bwrap_args;
    init_args(&bwrap_args);

    // Цільовий бінарник bwrap
    add_arg(&bwrap_args, "bwrap");

    // Для ізоляції /proc необхідно відв'язати PID namespace
    add_arg(&bwrap_args, "--unshare-pid");

    // 1. Базова ізоляція (монтуємо системні папки в read-only)
    const char *base_dirs[] = {"/usr", "/lib", "/lib64", "/bin", "/sbin", "/etc"};
    for (size_t i = 0; i < sizeof(base_dirs) / sizeof(base_dirs[0]); i++) {
        add_base_dir(&bwrap_args, base_dirs[i]);
    }

    // Ізоляція пристроїв та процесів
    add_arg(&bwrap_args, "--dev");
    add_arg(&bwrap_args, "/dev");
    add_arg(&bwrap_args, "--proc");
    add_arg(&bwrap_args, "/proc");

    // НОВЕ: Створюємо тимчасове сховище у пам'яті для /tmp
    add_arg(&bwrap_args, "--tmpfs");
    add_arg(&bwrap_args, "/tmp");

    // Флаги стану для CLI
    bool no_net = false;
    bool no_home = false;
    bool clean_env = false;
    char *target_bin = NULL;

    // Конфігурація getopt_long
    static struct option long_options[] = {
        {"no-net",    no_argument,       0, 'n'},
        {"no-home",   no_argument,       0, 'H'},
        {"clean-env", no_argument,       0, 'c'},
        {"bind",      required_argument, 0, 'b'},
        {"exec",      required_argument, 0, 'e'},
        {0,           0,                 0,  0 }
    };

    int opt;
    // Парсинг аргументів
    while ((opt = getopt_long(argc, argv, "nHcb:e:", long_options, NULL)) != -1) {
        switch (opt) {
            case 'n':
                no_net = true;
                break;
            case 'H':
                no_home = true;
                break;
            case 'c':
                clean_env = true;
                break;
            case 'b':
                // Перевірку доступу видалено (Fix TOCTOU). Делегуємо перевірку bwrap.
                add_arg(&bwrap_args, "--bind");
                add_arg(&bwrap_args, optarg);
                add_arg(&bwrap_args, optarg);
                break;
            case 'e':
                target_bin = strdup(optarg);
                goto end_parse;
            default:
                fprintf(stderr, "Використання: %s [-n] [-H] [-c] [-b <шлях>] -e <бінарник> [аргументи...]\n", argv[0]);
                free_args(&bwrap_args);
                return EXIT_FAILURE;
        }
    }

end_parse:
    if (!target_bin) {
        fprintf(stderr, "Помилка: необхідно вказати цільовий виконуваний файл через --exec або -e\n");
        free_args(&bwrap_args);
        return EXIT_FAILURE;
    }

    // Обробка мережі
    if (no_net) {
        add_arg(&bwrap_args, "--unshare-net");
    }

    // НОВЕ: Захист від витоку змінних оточення (напр., токенів)
    if (clean_env) {
        add_arg(&bwrap_args, "--clearenv");
        // Залишаємо TERM, щоб консольні програми могли коректно малювати інтерфейс
        const char *term = getenv("TERM");
        if (term) {
            add_arg(&bwrap_args, "--setenv");
            add_arg(&bwrap_args, "TERM");
            add_arg(&bwrap_args, term);
        }
    }

    // Обробка домашньої директорії користувача
    const char *home = getenv("HOME");
    if (home) {
        if (no_home) {
            add_arg(&bwrap_args, "--tmpfs");
            add_arg(&bwrap_args, home);
            
            // Захист від помилки відсутності CWD, якщо ми запускаємо з $HOME
            add_arg(&bwrap_args, "--chdir");
            add_arg(&bwrap_args, "/");
        } else {
            add_arg(&bwrap_args, "--ro-bind");
            add_arg(&bwrap_args, home);
            add_arg(&bwrap_args, home);
        }
    }

    // Маркер кінця аргументів bwrap
    add_arg(&bwrap_args, "--");
    add_arg(&bwrap_args, target_bin);

    // Додаємо решту аргументів для цільового бінарника
    for (int i = optind; i < argc; i++) {
        add_arg(&bwrap_args, argv[i]);
    }

    // Виконання execvp. Процес підміняється на bwrap.
    execvp("bwrap", bwrap_args.args);

    // Якщо дійшли сюди — сталася помилка запуску bwrap
    perror("Помилка виклику execvp для bwrap");
    free(target_bin);
    free_args(&bwrap_args);
    return EXIT_FAILURE;
}