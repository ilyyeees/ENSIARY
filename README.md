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

## Build and run

Requires a C++20 compiler, CMake 3.21+, and Qt 6 or Qt 5.15.

On Ubuntu or Debian, run these commands from the repository root.

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/ENSIARY
```

For Qt 5, use `qtbase5-dev qtbase5-dev-tools` and add `-DENSIARY_QT_MAJOR=5` when configuring.

Run tests with `ctest --test-dir build --output-on-failure`.

## License

ENSIARY is distributed under the terms in [LICENSE](LICENSE).
