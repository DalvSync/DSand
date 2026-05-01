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

typedef struct {
    char **args;
    size_t count;
    size_t capacity;
} ArgArray;

void init_args(ArgArray *arr) {
    arr->capacity = 16;
    arr->count = 0;
    arr->args = malloc(sizeof(char *) * arr->capacity);
    if (!arr->args) {
        perror("Memory allocation error (init_args)");
        exit(EXIT_FAILURE);
    }
}

void add_arg(ArgArray *arr, const char *arg) {
    if (arr->count + 1 >= arr->capacity) { 
        arr->capacity *= 2;
        char **new_args = realloc(arr->args, sizeof(char *) * arr->capacity);
        if (!new_args) {
            perror("Memory allocation error (add_arg)");
            exit(EXIT_FAILURE);
        }
        arr->args = new_args;
    }
    arr->args[arr->count++] = strdup(arg);
    if (!arr->args[arr->count - 1]) {
        perror("Memory allocation error (strdup)");
        exit(EXIT_FAILURE);
    }
    arr->args[arr->count] = NULL;
}

void free_args(ArgArray *arr) {
    for (size_t i = 0; i < arr->count; i++) {
        free(arr->args[i]);
    }
    free(arr->args);
}

void add_base_dir(ArgArray *arr, const char *path) {
    add_arg(arr, "--ro-bind-try");
    add_arg(arr, path);
    add_arg(arr, path);
}

int main(int argc, char *argv[]) {
    ArgArray bwrap_args;
    init_args(&bwrap_args);

    add_arg(&bwrap_args, "bwrap");

    add_arg(&bwrap_args, "--unshare-pid");

    const char *base_dirs[] = {"/usr", "/lib", "/lib64", "/bin", "/sbin", "/etc"};
    for (size_t i = 0; i < sizeof(base_dirs) / sizeof(base_dirs[0]); i++) {
        add_base_dir(&bwrap_args, base_dirs[i]);
    }

    add_arg(&bwrap_args, "--dev");
    add_arg(&bwrap_args, "/dev");
    add_arg(&bwrap_args, "--proc");
    add_arg(&bwrap_args, "/proc");
    add_arg(&bwrap_args, "--tmpfs");
    add_arg(&bwrap_args, "/tmp");

    bool no_net = false;
    bool no_home = false;
    bool clean_env = false;
    char *target_bin = NULL;

    static struct option long_options[] = {
        {"no-net",    no_argument,       0, 'n'},
        {"no-home",   no_argument,       0, 'H'},
        {"clean-env", no_argument,       0, 'c'},
        {"bind",      required_argument, 0, 'b'},
        {"exec",      required_argument, 0, 'e'},
        {0,           0,                 0,  0 }
    };

    int opt;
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
                add_arg(&bwrap_args, "--bind");
                add_arg(&bwrap_args, optarg);
                add_arg(&bwrap_args, optarg);
                break;
            case 'e':
                target_bin = strdup(optarg);
                goto end_parse;
            default:
                fprintf(stderr, "Using: %s [-n] [-H] [-c] [-b <path>] -e <program> [arguments...]\n", argv[0]);
                free_args(&bwrap_args);
                return EXIT_FAILURE;
        }
    }

end_parse:
    if (!target_bin) {
        fprintf(stderr, "Error: must specify target executable via --exec or -e\n");
        free_args(&bwrap_args);
        return EXIT_FAILURE;
    }

    if (no_net) {
        add_arg(&bwrap_args, "--unshare-net");
    }

    if (clean_env) {
        add_arg(&bwrap_args, "--clearenv");
        const char *term = getenv("TERM");
        if (term) {
            add_arg(&bwrap_args, "--setenv");
            add_arg(&bwrap_args, "TERM");
            add_arg(&bwrap_args, term);
        }
    }
    const char *home = getenv("HOME");
    if (home) {
        if (no_home) {
            add_arg(&bwrap_args, "--tmpfs");
            add_arg(&bwrap_args, home);
            add_arg(&bwrap_args, "--chdir");
            add_arg(&bwrap_args, "/");
        } else {
            add_arg(&bwrap_args, "--ro-bind");
            add_arg(&bwrap_args, home);
            add_arg(&bwrap_args, home);
        }
    }

    add_arg(&bwrap_args, "--");
    add_arg(&bwrap_args, target_bin);

    for (int i = optind; i < argc; i++) {
        add_arg(&bwrap_args, argv[i]);
    }

    execvp("bwrap", bwrap_args.args);

    perror("Error calling execvp for bwrap");
    free(target_bin);
    free_args(&bwrap_args);
    return EXIT_FAILURE;
}