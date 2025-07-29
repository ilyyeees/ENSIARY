# ENSIARY

[![Build and test](https://github.com/ilyyeees/ENSIARY/actions/workflows/build-and-test.yml/badge.svg)](https://github.com/ilyyeees/ENSIARY/actions/workflows/build-and-test.yml)

ENSIARY is a desktop library manager built with C++ and Qt Widgets. It tracks a resource catalog, library users, loans, reservations, events, and library statistics. It stores data locally in JSON files.

## Screenshots

These screenshots use a sample catalog and fictional users.

### Browse the catalog

Search by title, author, or keyword and filter by category and status. Select a resource to check it out or reserve it if someone already has it on loan.

![Resource Management tab showing the catalog, search filters, and a selected book on loan](docs/screenshots/catalog.png)

### Manage users

Find a user by name, email, or ID. Select **View Loans** to open their current loans and borrowing history.

![User Management tab showing user roles, account status, and current loan counts](docs/screenshots/users.png)

### Renew and return loans

The Loan Management tab shows current and overdue loans with their due dates. Select a loan to return the resource or renew it if eligible.

![Loan Management tab showing active loans and a separate overdue list](docs/screenshots/loans.png)

### Manage reservations

Open **Manage Reservations** from the User Management tab to see pending requests and their expiry dates. When a resource comes back, ENSIARY holds it for the first user in its queue.

![Reservation Management dialog showing active requests and their expiry dates](docs/screenshots/reservations.png)

## Requirements

- A C++20 compiler such as GCC 10+, Clang 12+, or a recent MSVC
- CMake 3.21 or newer
- Qt 6 or Qt 5.15 with the Core, Widgets, and Test components
- Ninja or Make

Qt 6 is the recommended configuration. The project is also compiled and tested with Qt 5 in CI.

On Ubuntu or Debian, install the Qt 6 development packages.

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools
```

For Qt 5, replace the Qt packages with `qtbase5-dev qtbase5-dev-tools`.

## Build and run

Configure an out-of-source release build.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Run the application from the repository root on Linux.

```bash
./build/ENSIARY
```

On macOS, open `build/ENSIARY.app`. Multi-configuration generators put the application in a configuration directory, for example `build/Release/ENSIARY.exe` on Windows.

For a manually installed Qt SDK, point CMake at the Qt prefix.

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/compiler_kit
```

When both Qt majors are installed, CMake selects Qt 6. Request Qt 5 explicitly with `-DENSIARY_QT_MAJOR=5`.

### Install on Linux

Install the binary, desktop entry, and icon under a chosen prefix.

```bash
cmake --install build --prefix "$HOME/.local"
```

Use `/usr/local` as the prefix for a system-wide install. That command may require `sudo`.

### Legacy qmake build

The original qmake project remains available.

```bash
mkdir build-qmake
cd build-qmake
qmake6 ../ENSIARY.pro   # use qmake for Qt 5
make -j"$(nproc)"
./ENSIARY
```

CMake is the maintained path for tests, sanitizer builds, installation, and CI.

## Tests

Run the domain tests without opening the GUI.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The suite covers borrowing, renewals, returns, overdue fines, reservation queue order, and edits during active loans. It also checks JSON round trips, migration from the previous format, and backup recovery.

Enable AddressSanitizer and UndefinedBehaviorSanitizer with GCC or Clang.

```bash
cmake -S . -B build-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DBUILD_TESTING=ON \
  -DENSIARY_ENABLE_SANITIZERS=ON
cmake --build build-sanitize --parallel
ctest --test-dir build-sanitize --output-on-failure
```

GitHub Actions runs the suite with Qt 5, Qt 6, and a Qt 6 sanitizer build on every push and pull request.

## Data storage

ENSIARY stores data in a `data` directory under Qt's `QStandardPaths::AppDataLocation`. It writes `library.json` atomically and falls back to `library.json.backup_previous` if the main file is missing or invalid. Saving unchanged data keeps the existing backup. Both files have a 64 MiB limit.

If neither snapshot exists, ENSIARY loads the older `resources.json`, `users.json`, `loans.json`, `reservations.json`, and `config.json` files. The next save writes a snapshot. During migration, ENSIARY groups each resource by its type, keeps completed history, and archives reservations that can no longer be fulfilled.

On a typical Linux desktop, the base location is under `~/.local/share`. Windows uses the user's application-data directory, and macOS uses the user's Application Support directory. Qt chooses the exact path from the application and operating-system settings.

Close ENSIARY before copying or restoring these files. ENSIARY locks its application-data directory and refuses to start a second local process against the same data.

## Project structure

| Path | Responsibility |
| --- | --- |
| `src/models/` | Resource, user, loan, and reservation state, validation, and JSON conversion |
| `src/services/library_manager.*` | Borrowing, returns, renewals, reservations, statistics, and workflow signals |
| `src/services/persistence_service.*` | Local JSON snapshots, validation, backup, and recovery |
| `src/dialogs/` | Resource, user, loan, and reservation dialogs |
| `src/mainwindow.*` | Application shell, tables, commands, notifications, and periodic maintenance |
| `resources/` | Embedded icon and Linux desktop entry |
| `tests/` | Headless domain and persistence regression tests |
| `uml/` | Class and sequence diagrams |

CMake builds the model and service layer as `ENSIARY::domain`. The GUI and tests link to that target, so workflow tests do not depend on widget setup.

## Troubleshooting

`Could not find Qt5/Qt6` means CMake cannot see a Qt development installation. Install the development packages or set `CMAKE_PREFIX_PATH` to the Qt kit directory.

Linux errors about the `xcb` platform plugin indicate missing desktop runtime libraries or a headless environment. Install the Qt platform dependencies supplied by your distribution. Domain tests do not require a display server.

Remove the build directory before switching it between Qt 5 and Qt 6. A CMake build tree keeps the Qt package selected during its first configuration.

## License

ENSIARY is distributed under the terms in [LICENSE](LICENSE).
