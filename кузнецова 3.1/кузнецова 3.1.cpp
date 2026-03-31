#include <iostream>
#include <windows.h>
#include <sql.h>
#include <sqlext.h>
#include <string>
#include <vector>
#include <fstream>
#include <iomanip>
#include <regex>

using namespace std;

// --- СЛУЖЕБНЫЕ ФУНКЦИИ ---

// Установка цвета консоли (для ошибок и успехов)
void setColor(int color) {
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), color);
}

// Обрезка текста (Группа Б)
string truncate(string text) {
    if (text.length() > 15) return text.substr(0, 12) + "...";
    return text;
}

// Валидация ввода числа (Группа Б)
int inputInt() {
    string s;
    while (true) {
        cin >> s;
        if (regex_match(s, regex("^[0-9]+$"))) return stoi(s);
        setColor(12); cout << "Ошибка! Введите число: "; setColor(7);
    }
}

// --- ФУНКЦИИ РАБОТЫ С БД ---

// 1. Добавление файла (Параметризация + Валидация)
void addResource(SQLHDBC hDbc) {
    string name;
    cout << "Введите имя файла: ";
    cin.ignore(); getline(cin, name);

    // Запрещенные символы (Группа Б)
    if (regex_search(name, regex(R"([\\/:*?"<>|])"))) {
        setColor(12); cout << "Ошибка: Недопустимые символы в имени!" << endl; setColor(7);
        system("pause"); return;
    }

    cout << "Выберите категорию (1-Документы, 2-Медиа, 3-Архивы): ";
    int catID = inputInt();
    cout << "Введите размер (в байтах): ";
    long long size = _strtoui64(to_string(inputInt()).c_str(), NULL, 10);

    SQLHSTMT hStmt;
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

    // Параметризованный запрос (Защита от инъекций)
    const char* sql = "INSERT INTO Resources (Name, Size, CategoryID, OwnerID, isDeleted) VALUES (?, ?, ?, 1, 0)";
    SQLPrepareA(hStmt, (SQLCHAR*)sql, SQL_NTS);

    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 255, 0, (SQLPOINTER)name.c_str(), 0, NULL);
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &size, 0, NULL);
    SQLBindParameter(hStmt, 3, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &catID, 0, NULL);

    if (SQLExecute(hStmt) == SQL_SUCCESS) {
        setColor(10); cout << "Файл успешно добавлен!" << endl; setColor(7);
    }
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    system("pause");
}

// 2. Просмотр с пагинацией и сортировкой (Группа А и Б)
void viewResources(SQLHDBC hDbc) {
    int page = 0;
    int pageSize = 5;
    string sortCol = "ResourceID";

    cout << "Сортировать по: 1-ID, 2-Имени, 3-Размеру: ";
    int s = inputInt();
    if (s == 2) sortCol = "Name"; else if (s == 3) sortCol = "Size";

    while (true) {
        system("cls");
        SQLHSTMT hStmt;
        SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

        string query = "SELECT ResourceID, Name, Size FROM Resources WHERE isDeleted = 0 ORDER BY "
            + sortCol + " OFFSET " + to_string(page * pageSize) + " ROWS FETCH NEXT "
            + to_string(pageSize) + " ROWS ONLY";

        SQLExecDirectA(hStmt, (SQLCHAR*)query.c_str(), SQL_NTS);

        cout << "--- СПИСОК ФАЙЛОВ (Страница " << page + 1 << ") ---" << endl;
        cout << left << setw(5) << "ID" << setw(20) << "Название" << setw(15) << "Размер" << endl;
        cout << string(40, '-') << endl;

        char name[255]; int id; long long size;
        bool hasData = false;
        while (SQLFetch(hStmt) == SQL_SUCCESS) {
            SQLGetData(hStmt, 1, SQL_C_SLONG, &id, 0, NULL);
            SQLGetData(hStmt, 2, SQL_C_CHAR, name, 255, NULL);
            SQLGetData(hStmt, 3, SQL_C_SBIGINT, &size, 0, NULL);
            cout << left << setw(5) << id << setw(20) << truncate(name) << setw(15) << size << endl;
            hasData = true;
        }

        cout << "\n[8] Назад  [9] Вперед  [0] Меню: ";
        int nav = inputInt();
        if (nav == 9 && hasData) page++;
        else if (nav == 8 && page > 0) page--;
        else { SQLFreeHandle(SQL_HANDLE_STMT, hStmt); break; }
        SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    }
}

// 3. Мягкое удаление (Корзина)
void deleteToTrash(SQLHDBC hDbc) {
    cout << "Введите ID для удаления в корзину: ";
    int id = inputInt();

    SQLHSTMT hStmt;
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    const char* sql = "UPDATE Resources SET isDeleted = 1 WHERE ResourceID = ?";
    SQLPrepareA(hStmt, (SQLCHAR*)sql, SQL_NTS);
    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &id, 0, NULL);

    if (SQLExecute(hStmt) == SQL_SUCCESS) cout << "Перемещено в корзину." << endl;
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    system("pause");
}

// 4. Статистика (Агрегация)
void showStats(SQLHDBC hDbc) {
    SQLHSTMT hStmt;
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    SQLExecDirectA(hStmt, (SQLCHAR*)"SELECT COUNT(*), SUM(Size) FROM Resources WHERE isDeleted = 0", SQL_NTS);

    if (SQLFetch(hStmt) == SQL_SUCCESS) {
        int count; long long total;
        SQLGetData(hStmt, 1, SQL_C_SLONG, &count, 0, NULL);
        SQLGetData(hStmt, 2, SQL_C_SBIGINT, &total, 0, NULL);
        cout << "\nФайлов в базе: " << count << "\nОбщий вес: " << total << " байт" << endl;
    }
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    system("pause");
}

// --- MAIN ---

int main() {
    setlocale(LC_ALL, "Russian");
    SQLHENV hEnv; SQLHDBC hDbc;
    SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv);
    SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION, (void*)SQL_OV_ODBC3, 0);
    SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc);

    // Строка подключения (проверь имя сервера!)
    string cStr = "Driver={ODBC Driver 17 for SQL Server};Server=.\\SQLEXPRESS;Database=ByteKeeperDB;Trusted_Connection=yes;";
    if (SQLDriverConnectA(hDbc, NULL, (SQLCHAR*)cStr.c_str(), SQL_NTS, NULL, 0, NULL, SQL_DRIVER_NOPROMPT) < 0) {
        cout << "Ошибка БД!"; return -1;
    }

    int menu;
    do {
        system("cls");
        cout << "=== BYTEKEEPER: УПРАВЛЕНИЕ АКТИВАМИ ===\n";
        cout << "1. Просмотр файлов (Пагинация/Сортировка)\n";
        cout << "2. Добавить новый файл\n";
        cout << "3. Удалить в корзину (Soft Delete)\n";
        cout << "4. Статистика базы\n";
        cout << "0. Выход\n";
        cout << "Выбор: ";
        menu = inputInt();

        switch (menu) {
        case 1: viewResources(hDbc); break;
        case 2: addResource(hDbc); break;
        case 3: deleteToTrash(hDbc); break;
        case 4: showStats(hDbc); break;
        }
    } while (menu != 0);

    SQLDisconnect(hDbc);
    SQLFreeHandle(SQL_HANDLE_DBC, hDbc);
    SQLFreeHandle(SQL_HANDLE_ENV, hEnv);
    return 0;
}