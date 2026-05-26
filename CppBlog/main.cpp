#include "crow.h"
#include <sqlite3.h>
#include <iostream>
#include <vector>
#include <string>

void init_db() {
    sqlite3* db;
    sqlite3_open("blog.db", &db);
    const char* sql = "CREATE TABLE IF NOT EXISTS posts ("
                      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                      "title TEXT NOT NULL,"
                      "content TEXT NOT NULL,"
                      "media_url TEXT);";
    sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
    sqlite3_close(db);
}

int main() {
    init_db();
    crow::SimpleApp app;

    // 1. Главная страница
    CROW_ROUTE(app, "/")([](){
        auto page = crow::mustache::load("index.html");
        return page.render();
    });

    // 2. Получить все посты (GET)
    CROW_ROUTE(app, "/api/posts")([](){
        sqlite3* db;
        sqlite3_open("blog.db", &db);
        
        sqlite3_stmt* stmt;
        const char* sql = "SELECT id, title, content, media_url FROM posts;";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);

        crow::json::wvalue response;
        size_t index = 0;

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int id = sqlite3_column_int(stmt, 0);
            std::string title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            std::string content = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
            const char* media_text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
            std::string media_url = media_text ? media_text : "";

            response[index]["id"] = id;
            response[index]["title"] = title;
            response[index]["content"] = content;
            response[index]["media_url"] = media_url;
            index++;
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return response;
    });

    // 3. Добавление поста (POST) — с глубокой отладкой ошибок
    CROW_ROUTE(app, "/api/posts/add").methods(crow::HTTPMethod::POST)([](const crow::request& req){
        std::cout << "\n[C++ LOG] Получен новый POST-запрос!" << std::endl;
        std::cout << "[C++ LOG] Размер тела запроса (body): " << req.body.size() << " байт" << std::endl;

        auto json_data = crow::json::load(req.body);
        if (!json_data) {
            std::cout << "[C++ ERROR] Ошибка! Crow не смог распарсить req.body в JSON. Возможно, превышен лимит или битый формат." << std::endl;
            return crow::response(400, "Некорректный JSON");
        }

        if (!json_data.has("title") || !json_data.has("content")) {
            std::cout << "[C++ ERROR] Ошибка! В JSON отсутствуют обязательные поля 'title' или 'content'." << std::endl;
            return crow::response(400, "Отсутствуют поля");
        }

        std::string title = json_data["title"].s();
        std::string content = json_data["content"].s();
        
        std::string media_url = "";
        if (json_data.has("media_url")) {
            media_url = json_data["media_url"].s();
            std::string status = media_url.empty() ? "пустая" : "содержит Base64 строку";
            std::cout << "[C++ LOG] Картинка в запросе: " << status << " (длина строки: " << media_url.size() << ")" << std::endl;
        }

        sqlite3* db;
        int rc = sqlite3_open("blog.db", &db);
        if (rc != SQLITE_OK) {
            std::cout << "[C++ ERROR] Ошибка подключения к blog.db: " << sqlite3_errmsg(db) << std::endl;
            return crow::response(500, "Ошибка БД");
        }

        sqlite3_stmt* stmt;
        const char* sql = "INSERT INTO posts (title, content, media_url) VALUES (?, ?, ?);";
        rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) {
            std::cout << "[C++ ERROR] Ошибка компиляции SQL-запроса: " << sqlite3_errmsg(db) << std::endl;
            std::cout << "[C++ HINT] Возможно, в таблице 'posts' всё ещё нет колонки 'media_url'. Удалите старый файл blog.db!" << std::endl;
            sqlite3_close(db);
            return crow::response(500, "Ошибка SQL структуры");
        }
        
        sqlite3_bind_text(stmt, 1, title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, content.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, media_url.c_str(), -1, SQLITE_TRANSIENT);

        rc = sqlite3_step(stmt);
        if (rc != SQLITE_DONE) {
            std::cout << "[C++ ERROR] SQLite отказался записывать данные: " << sqlite3_errmsg(db) << std::endl;
            sqlite3_finalize(stmt);
            sqlite3_close(db);
            return crow::response(500, "Ошибка записи SQLite");
        }

        int64_t new_id = sqlite3_last_insert_rowid(db);
        std::cout << "[C++ SUCCESS] Успех! Пост успешно добавлен в БД под ID: " << new_id << "\n" << std::endl;

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        crow::json::wvalue response;
        response["status"] = "success";
        response["id"] = new_id;
        return crow::response(response);
    });

    app.port(18080).multithreaded().run();
}