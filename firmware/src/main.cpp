/*
 * This file is part of the Thread-Tealight project <https://github.com/Kampi/Thread-Tealight>.
 * Copyright (c) 2027 Daniel Kampert.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "app_task.h"

#include <cstdlib>

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(app, CONFIG_CHIP_APP_LOG_LEVEL);

/** @brief  Entry point, runs the application.
 *  @return EXIT_FAILURE in case of an error, otherwise it doesn't return
 */
int main()
{
    CHIP_ERROR error = AppTask::Instance().Run();

    LOG_ERR("Application stopped: %" CHIP_ERROR_FORMAT, error.Format());

    return (error == CHIP_NO_ERROR) ? EXIT_SUCCESS : EXIT_FAILURE;
}
