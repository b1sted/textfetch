/* SPDX-License-Identifier: MIT */

#ifndef UI_H
#define UI_H

/**
 * Renders the user@hostname header with an underline separator.
 * Colors are applied only if the output is a TTY.
 *
 * @param username Current user's login name.
 * @param nodename System hostname.
 */
void ui_render_header(const char *username, const char *nodename);

/**
 * Prints a labeled system property formatted nicely.
 * Example output: "OS: Debian GNU/Linux"
 *
 * When deferred output is active, the formatted line is appended to an
 * internal buffer instead of being written to stdout immediately.
 *
 * @param label The property name (e.g., "OS", "Kernel").
 * @param information The property value.
 */
void ui_print_info(const char *label, const char *information);

/**
 * Starts buffering ui_print_info() output.
 *
 * Any previously buffered but unflushed content is discarded.
 */
void ui_defer_begin(void);

/**
 * Stops buffering ui_print_info() output.
 *
 * Subsequent calls print directly to stdout. The buffered content is kept
 * until ui_defer_flush() is called.
 */
void ui_defer_end(void);

/**
 * Writes the buffered ui_print_info() output to stdout and releases any
 * dynamically allocated buffer storage.
 */
void ui_defer_flush(void);

/**
 * Displays the usage instructions and available command-line options.
 * Automatically adjusts formatting based on the global color configuration.
 *
 * @param prog_name The name of the executable, typically passed from argv[0].
 */
void ui_print_help(const char *prog_name);

/**
 * Displays the current program version information.
 *
 * @param app_version The version string to display (e.g., "1.0-alpha").
 */
void ui_print_version(const char *app_version);

#endif /* UI_H */
