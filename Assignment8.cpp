/*
 * ============================================================================
 * Program Name : EECS 348 Assignment 8 - MySQL Facade version of Assignment 7
 * Description  : A modified copy of Raika Zolfagharimanesh's Assignment 7
 *                program. Every SQL command now goes through one Facade class,
 *                MySQLFacade, whose only method is sqlCommand(std::string).
 *                The Facade connects to the EECS MySQL server and runs each
 *                command. The program drops and recreates the tables Course,
 *                Enrollment, Faculty, Offering and Student, fills each table
 *                from its CSV file, then runs the twelve Assignment 7 queries
 *                and prints each query's number, its text and a result table.
 * Inputs       : - Typed at the prompts: KU login ID (without 348f26_), the
 *                  assigned database name (348f26_<login ID>), the MySQL
 *                  password (hidden while it is typed), and an optional new
 *                  ZIP code for BOB NORBERT (Enter uses Overland Park 66210).
 *                - course.csv, enrollment.csv, faculty.csv, offering.csv and
 *                  student.csv, looked for in the program's folder first and
 *                  then in the current folder.
 * Outputs      : One line for each table built, then for each of the twelve
 *                queries a "QUERY n" banner, the query text, the number of
 *                rows changed (queries 10 and 12) and the result table with
 *                its row count. Errors (missing CSV file, bad login, SQL
 *                errors) are printed to stderr and the program exits with 1.
 * Build        : g++ Assignment8.cpp -o Assignment8 -lmysqlcppconn
 * Run          : ./Assignment8
 * Collaborators: Raika Zolfagharimanesh wrote the Assignment 7 program that
 *                this file modifies (sent to me for Assignment 8). Her code
 *                is marked [A7] below.
 * Other sources: - OpenAI ChatGPT (GPT-6), https://chatgpt.com : Raika's
 *                  Assignment 7 prologue says it generated her program.
 *                - Claude Opus 5.5 (Anthropic), https://www.anthropic.com/claude ,
 *                  run through the Google Antigravity CLI (agy),
 *                  https://antigravity.google : wrote the Assignment 8 version
 *                  of this program from my prompt. Code marked [A8-Claude].
 *                - Gemini 4 Neon (Google), through the same CLI: its version
 *                  is compared in Assignment8GenAI.pdf; none of its code is
 *                  used in this file.
 *                - Claude Code (Anthropic), https://claude.com/claude-code :
 *                  helped me make and test the changes marked [A8-JW].
 *                - MySQL Connector/C++ 1.1 Developer Guide:
 *                  https://dev.mysql.com/doc/connector-cpp/1.1/en/
 * Author       : Justin Whitaker (Assignment 8 changes). Original Assignment 7
 *                program by Raika Zolfagharimanesh.
 * Creation Date: December 9, 2026 (Assignment 7 original: November 5, 2026)
 * Code origin tags used on every block and line below:
 *   [A7]        Raika Zolfagharimanesh's Assignment 7 code, kept as it was
 *   [A8-Claude] Assignment 8 code written by Claude Opus 5.5, used as generated
 *   [A8-JW]     code I (Justin Whitaker) added or changed after picking the
 *               Claude version (see section g of Assignment8GenAI.pdf)
 * ============================================================================
 */
#include <iostream>                     // [A7] cout, cerr and cin for the console
#include <iomanip>                      // [A7] setw and left, used to line up table columns
#include <memory>                       // [A7] unique_ptr, which deletes Connector/C++ objects for us
#include <string>                       // [A7] std::string
#include <vector>                       // [A7] std::vector
#include <algorithm>                    // [A7] std::max, used when sizing columns
#include <stdexcept>                    // [A7] runtime_error for file and setup problems
#include <cctype>                       // [A7] isspace, isdigit and isalnum
#include <cstdint>                      // [A8-JW] uint64_t, the type of the "rows changed" count
#include <fstream>                      // [A8-Claude] ifstream, used to read the CSV files
#include <termios.h>                    // [A7] turns terminal echo off while the password is typed
#include <unistd.h>                     // [A7] isatty and STDIN_FILENO
#include <mysql_driver.h>               // [A7] MySQL_Driver and get_mysql_driver_instance()
#include <mysql_connection.h>           // [A7] the MySQL version of sql::Connection
#include <cppconn/statement.h>          // [A7] sql::Statement, which sends SQL text to the server
#include <cppconn/resultset.h>          // [A7] sql::ResultSet, the rows a SELECT sends back
#include <cppconn/resultset_metadata.h> // [A7] column count and column names of a result
#include <cppconn/exception.h>          // [A7] sql::SQLException, thrown when the server reports an error
// [A8-Claude] Raika's #include <cppconn/prepared_statement.h> was removed: the
//             Facade only takes SQL text, so prepared statements are not used.

using namespace std;                    // [A7] lets the code say string instead of std::string

// [A8-Claude] What sqlCommand gives back. For a SELECT it holds the column
// names and every row as text, so no code outside the Facade ever handles a
// Connector/C++ object.
// [A8-JW] Removed Claude's hasResultSet flag (nothing read it) and added
// rowsChanged so INSERT and UPDATE can report how many rows they affected.
struct SqlResult {
    vector<string> headers;             // [A8-Claude] column names, in the order the SELECT listed them
    vector<vector<string> > rows;       // [A8-Claude] one inner vector per row; SQL NULL is stored as "NULL"
    uint64_t rowsChanged = 0;           // [A8-JW] rows affected by an INSERT, UPDATE or DELETE
};

// [A8-Claude] The Facade for the MySQL RDBMS, made from Raika's
// DatabaseConnection class. The constructor connects to mysql.eecs.ku.edu and
// the class has exactly one method, sqlCommand(std::string). The driver,
// connection, statement, result set and metadata objects stay hidden inside.
// [A8-JW] One sql::Statement is now made when the Facade connects and is
// reused by every command (Claude's version made a new one for each command).
class MySQLFacade {
    unique_ptr<sql::Connection> connection; // [A7] the open connection; declared first so it is closed last
    unique_ptr<sql::Statement> statement;   // [A8-JW] the one statement object that every command reuses
public:
    // [A7] Log in to the KU EECS MySQL server and select the assigned database.
    MySQLFacade(const string& username, const string& password,
                const string& database) {
        sql::mysql::MySQL_Driver* driver = sql::mysql::get_mysql_driver_instance(); // [A7] get the MySQL driver
        connection.reset(driver->connect("tcp://mysql.eecs.ku.edu:3306", username, password)); // [A7] log in to the server
        connection->setSchema(database);                       // [A7] use the student's own database
        statement.reset(connection->createStatement());        // [A8-JW] make the reusable statement once
    }

    // [A8-Claude] The Facade's only method. It runs any SQL command (CREATE,
    // DROP, INSERT INTO, UPDATE, DELETE or SELECT) and returns what happened.
    // If the server rejects the command, sql::SQLException reaches the caller.
    SqlResult sqlCommand(std::string command) {
        SqlResult result;                                      // [A8-Claude] starts with no rows and nothing changed
        if (statement->execute(command)) {                     // [A8-Claude] execute() is true when rows came back
            unique_ptr<sql::ResultSet> rs(statement->getResultSet()); // [A8-Claude] take the rows; deleted when this block ends
            sql::ResultSetMetaData* meta = rs->getMetaData();  // [A7] column details (owned by rs, so not deleted here)
            const unsigned int cols = meta->getColumnCount();  // [A7] how many columns the result has
            for (unsigned int c = 1; c <= cols; ++c)           // [A7] Connector/C++ numbers columns from 1
                result.headers.push_back(meta->getColumnLabel(c)); // [A7] save each column name
            while (rs->next()) {                               // [A7] step through the rows one at a time
                vector<string> row;                            // [A7] text of the current row
                for (unsigned int c = 1; c <= cols; ++c)       // [A7] every column in that row
                    row.push_back(rs->isNull(c) ? string("NULL") : string(rs->getString(c))); // [A7] show SQL NULL as "NULL"
                result.rows.push_back(row);                    // [A8-Claude] keep the row for the caller
            }
        } else {                                               // [A8-JW] no rows: CREATE, DROP, INSERT, UPDATE or DELETE
            result.rowsChanged = statement->getUpdateCount();  // [A8-JW] ask the server how many rows changed
        }
        return result;                                         // [A8-Claude] hand everything back to the caller
    }
};

// [A8-JW] Reads one CSV file a row at a time. It replaces Claude's CsvFile
// class, which read the whole file into a vector of rows before anything was
// inserted; the parsing rules themselves are Claude's. It removes the UTF-8
// byte-order mark, the '\r' of Windows line endings and the spaces around each
// field, accepts "quoted" fields, and skips blank lines.
class CsvReader {
    ifstream in;                        // [A8-JW] the open CSV file
    string fileName;                    // [A8-JW] the file's path, used in error messages
    size_t lineNo = 0;                  // [A8-Claude] line number of the last line read

    // [A8-Claude] Remove spaces, tabs and '\r' from both ends of a piece of text.
    static string trim(const string& s) {
        size_t b = 0, e = s.size();                                         // [A8-Claude] first index and one past the last
        while (b < e && isspace(static_cast<unsigned char>(s[b]))) ++b;     // [A8-Claude] skip whitespace at the front
        while (e > b && isspace(static_cast<unsigned char>(s[e - 1]))) --e; // [A8-Claude] skip whitespace at the back
        return s.substr(b, e - b);                                          // [A8-Claude] the text in between
    }

    // [A8-Claude] Split one line at the commas that are not inside quotes.
    static vector<string> splitLine(const string& line) {
        vector<string> fields;                     // [A8-Claude] finished fields
        string field;                              // [A8-Claude] the field being built
        bool inQuotes = false;                     // [A8-Claude] true between an opening and a closing quote
        for (size_t i = 0; i < line.size(); ++i) { // [A8-Claude] look at each character in turn
            char ch = line[i];                     // [A8-Claude] the current character
            if (inQuotes) {                        // [A8-Claude] inside quotes a comma is ordinary data
                if (ch == '"') {                   // [A8-Claude] a quote ends the field, unless it is doubled
                    if (i + 1 < line.size() && line[i + 1] == '"') { field += '"'; ++i; } // [A8-Claude] "" stands for one "
                    else inQuotes = false;         // [A8-Claude] the closing quote
                } else field += ch;                // [A8-Claude] any other character inside quotes
            } else if (ch == '"') inQuotes = true; // [A8-Claude] an opening quote
            else if (ch == ',') { fields.push_back(trim(field)); field.clear(); } // [A8-Claude] a comma ends the field
            else field += ch;                      // [A8-Claude] any other character outside quotes
        }
        fields.push_back(trim(field));             // [A8-Claude] the last field has no comma after it
        return fields;                             // [A8-Claude] every field on the line
    }

    // [A8-JW] Read the next line that is not blank and split it into fields.
    // Returns false at the end of the file. The clean-up steps are Claude's.
    bool nextLine(vector<string>& fields) {
        string line;                                            // [A8-Claude] text of the line just read
        while (getline(in, line)) {                             // [A8-Claude] stops when the file runs out
            ++lineNo;                                           // [A8-Claude] count every line, blank or not
            if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) // [A8-Claude] byte-order mark at the very start?
                line.erase(0, 3);                               // [A8-Claude] drop it so the first column name is clean
            if (!line.empty() && line[line.size() - 1] == '\r') // [A8-Claude] Windows line ending?
                line.erase(line.size() - 1);                    // [A8-Claude] drop the '\r'
            if (trim(line).empty()) continue;                   // [A8-Claude] skip blank lines
            fields = splitLine(line);                           // [A8-JW] give the fields to the caller
            return true;                                        // [A8-JW] a line was found
        }
        return false;                                           // [A8-JW] nothing left in the file
    }
public:
    vector<string> header;              // [A8-Claude] column names from the first line of the file

    // [A8-JW] Open the file and read its header line. The file was already
    // found by TableManager::findCsv, so only an empty file is reported here.
    explicit CsvReader(const string& path)
        : in(path.c_str(), ios::in | ios::binary), fileName(path) { // [A8-Claude] binary mode keeps the '\r' so it can be removed
        if (!nextLine(header)) throw runtime_error(path + " is empty."); // [A8-Claude] no header line at all
    }

    // [A8-JW] Put the next data row into fields; returns false at the end of the file.
    bool nextRow(vector<string>& fields) {
        if (!nextLine(fields)) return false;                    // [A8-JW] no more rows
        if (fields.size() != header.size())                     // [A8-Claude] every row needs one value per column
            throw runtime_error(fileName + " line " + to_string(lineNo) + " has " +   // [A8-Claude] say where the bad row is
                                to_string(fields.size()) + " fields; expected " +    // [A8-Claude] how many it has
                                to_string(header.size()) + ".");                     // [A8-Claude] and how many it needs
        return true;                                            // [A8-JW] fields now holds one row
    }
};

// [A8-Claude] Raika's TableManager, changed to (a) reach MySQL only through
// MySQLFacade::sqlCommand, (b) use the table names without the 7, and
// (c) take the rows from the CSV files instead of about 80 hard-coded INSERTs.
class TableManager {
    MySQLFacade& db;                    // [A8-Claude] the Facade (Raika's version held an sql::Connection&)
    string dataDir;                     // [A8-JW] the program's folder, where the CSV files are looked for first

    // [A8-Claude] Everything needed to build one table.
    // [A8-JW] The members are now fixed C strings instead of std::string, so
    // the table list below is plain constant data that never allocates memory.
    struct TableSpec {
        const char* name;               // [A8-Claude] table name
        const char* createSql;          // [A8-Claude] its CREATE TABLE statement
        const char* csvFile;            // [A8-Claude] the CSV file that holds its rows
    };

    // [A8-Claude] Turn one CSV value into an SQL literal: an empty value becomes
    // NULL; anything else is put in single quotes with ' and \ escaped. MySQL
    // converts quoted numbers and dates to the column's type.
    static string sqlLiteral(const string& value) {
        if (value.empty()) return "NULL";          // [A8-Claude] blank field, e.g. a missing FacSupervisor
        string out = "'";                          // [A8-Claude] opening quote
        for (char ch : value) {                    // [A8-Claude] copy the value one character at a time
            if (ch == '\'') out += "''";           // [A8-Claude] a quote inside text is written twice
            else if (ch == '\\') out += "\\\\";    // [A8-Claude] a backslash is written twice
            else out += ch;                        // [A8-Claude] everything else is copied as is
        }
        return out + "'";                          // [A8-Claude] closing quote
    }

    // [A8-Claude] faculty.csv writes dates as M/D/YYYY, but a MySQL DATE needs
    // YYYY-MM-DD. Values that are not exactly M/D/YYYY come back unchanged.
    static string toSqlDate(const string& v) {
        size_t s1 = v.find('/');                                       // [A8-Claude] first slash
        if (s1 == string::npos) return v;                              // [A8-Claude] no slash: not a date
        size_t s2 = v.find('/', s1 + 1);                               // [A8-Claude] second slash
        if (s2 == string::npos || v.find('/', s2 + 1) != string::npos) return v; // [A8-Claude] need exactly two slashes
        string m = v.substr(0, s1), d = v.substr(s1 + 1, s2 - s1 - 1), y = v.substr(s2 + 1); // [A8-Claude] month, day, year
        auto allDigits = [](const string& s) {                         // [A8-Claude] true if s is non-empty and only digits
            for (char ch : s) if (!isdigit(static_cast<unsigned char>(ch))) return false; // [A8-Claude] found a non-digit
            return !s.empty();                                         // [A8-Claude] an empty part does not count
        };
        if (!allDigits(m) || !allDigits(d) || !allDigits(y) ||
            m.size() > 2 || d.size() > 2 || y.size() != 4) return v;   // [A8-Claude] not M/D/YYYY, leave it alone
        return y + "-" + (m.size() == 1 ? "0" : "") + m + "-" + (d.size() == 1 ? "0" : "") + d; // [A8-Claude] e.g. 2008-04-15
    }

    // [A8-Claude] A header name goes straight into the SQL text, so it must be
    // a plain identifier (letters, digits and '_' only).
    static void checkIdentifier(const string& name, const string& fileName) {
        bool ok = !name.empty();                                        // [A8-Claude] an empty name is not allowed
        for (char ch : name)                                            // [A8-Claude] check every character
            if (!isalnum(static_cast<unsigned char>(ch)) && ch != '_') ok = false; // [A8-Claude] anything else is rejected
        if (!ok) throw runtime_error("Invalid column name '" + name + "' in " + fileName); // [A8-Claude] stop with a clear message
    }

    // [A8-JW] Find a CSV file: first next to the program, then in the current
    // folder. Claude's version only looked next to the program.
    string findCsv(const string& fileName) const {
        if (ifstream((dataDir + fileName).c_str()).good()) return dataDir + fileName; // [A8-JW] found beside the program
        if (ifstream(fileName.c_str()).good()) return fileName;                     // [A8-JW] found in the current folder
        throw runtime_error("Cannot find " + fileName +                             // [A8-JW] not found anywhere:
                            " in the program's folder or the current folder.");     // [A8-JW] stop before any table is dropped
    }

    // [A8-JW] Read one CSV file and load all of its rows with ONE multi-row
    // INSERT through the Facade (Claude's version sent one INSERT per row).
    // The CSV header gives the column list, so student.csv's different column
    // order still puts each value in the right column. Returns the row count.
    size_t loadCsv(const string& table, const string& path) {
        CsvReader csv(path);                                           // [A8-JW] open the file and read its header
        string columns;                                                // [A8-Claude] "col1, col2, ..." text
        for (size_t c = 0; c < csv.header.size(); ++c) {               // [A8-Claude] each name in the header
            checkIdentifier(csv.header[c], path);                      // [A8-Claude] refuse anything but a plain name
            columns += (c ? ", " : "") + csv.header[c];                // [A8-Claude] commas between the names
        }
        string sql = "INSERT INTO " + table + " (" + columns + ") VALUES "; // [A8-JW] start of the single INSERT
        size_t count = 0;                                              // [A8-JW] rows added to the INSERT so far
        vector<string> fields;                                         // [A8-JW] values of the current row
        while (csv.nextRow(fields)) {                                  // [A8-JW] one row at a time until the file ends
            sql += (count ? ", (" : "(");                              // [A8-JW] rows are separated by commas
            for (size_t c = 0; c < fields.size(); ++c)                 // [A8-Claude] each value in the row
                sql += (c ? ", " : "") + sqlLiteral(toSqlDate(fields[c])); // [A8-Claude] fix dates, then quote or NULL
            sql += ")";                                                // [A8-JW] close this row's values
            ++count;                                                   // [A8-JW] one more row
        }
        if (count == 0) return 0;                                      // [A8-JW] header only: nothing to insert
        try {
            db.sqlCommand(sql);                                        // [A8-JW] send the whole table in one statement
        } catch (const sql::SQLException& e) {                         // [A8-Claude] the server rejected a value
            throw runtime_error("Loading " + path + " into " + table + " failed: " + e.what()); // [A8-Claude] name the file
        }
        return count;                                                  // [A8-Claude] how many rows were loaded
    }
public:
    // [A8-JW] Keeps the Facade and the program's folder (Claude passed the folder to recreateTables).
    TableManager(MySQLFacade& facade, const string& folder) : db(facade), dataDir(folder) {}

    // [A8-Claude] Drop and recreate the five tables, then fill each from its CSV file.
    void recreateTables() {
        // [A8-Claude] The CREATE TABLE statements from the Assignment 8 handout,
        // each paired with its CSV file, in Raika's original table order.
        // [A8-JW] A static array instead of Claude's vector (see TableSpec).
        static const TableSpec setup[] = {
            {"Student",
             R"A8SQL(CREATE TABLE Student (StdNo CHAR(11), StdFirstName VARCHAR(50), StdLastName VARCHAR(50), StdCity VARCHAR(50), StdState CHAR(2), StdZip CHAR(10), StdMajor CHAR(6), StdClass CHAR(6), StdGPA DECIMAL(3,2) DEFAULT 0, PRIMARY KEY (StdNo)))A8SQL",
             "student.csv"},                                               // [A8-Claude] Student table
            {"Faculty",
             R"A8SQL(CREATE TABLE Faculty (FacNo CHAR(11), FacFirstName VARCHAR(30), FacLastName VARCHAR(30), FacCity VARCHAR(30),FacState CHAR(2), FacDept CHAR(10), FacRank CHAR(4), FacSalary DECIMAL(10,2), FacSupervisor CHAR(11), FacHireDate DATE, FacZipCode CHAR(10), PRIMARY KEY (FacNo)))A8SQL",
             "faculty.csv"},                                               // [A8-Claude] Faculty table
            {"Course",
             R"A8SQL(CREATE TABLE Course (CourseNo CHAR(6), CrsDesc VARCHAR(50), CrsUnits INTEGER, PRIMARY KEY (CourseNo)))A8SQL",
             "course.csv"},                                                // [A8-Claude] Course table
            {"Offering",
             R"A8SQL(CREATE TABLE Offering (OfferNo INTEGER, CourseNo CHAR(6), OffTerm CHAR(6), OffYear INTEGER, OffLocation VARCHAR(30), OffTime VARCHAR(10), FacNo CHAR(11), OffDays CHAR(6) DEFAULT 'MW', PRIMARY KEY (OfferNo)))A8SQL",
             "offering.csv"},                                              // [A8-Claude] Offering table
            {"Enrollment",
             R"A8SQL(CREATE TABLE Enrollment (OfferNo INTEGER, StdNo CHAR(11), EnrGrade DECIMAL(3,2), PRIMARY KEY (OfferNo, StdNo)))A8SQL",
             "enrollment.csv"}                                             // [A8-Claude] Enrollment table
        };
        const size_t tableCount = sizeof(setup) / sizeof(setup[0]);        // [A8-JW] number of tables (5)

        // [A8-JW] Find all five CSV files before anything is dropped, so a
        // missing file cannot leave the database with its tables deleted.
        vector<string> paths;                                              // [A8-JW] where each CSV file was found
        for (const TableSpec& t : setup) paths.push_back(findCsv(t.csvFile)); // [A8-JW] throws if one is missing

        // [A7] Rebuilding the tables keeps repeated runs from adding duplicate rows.
        // [A8-Claude] The table names no longer end in 7, and DROP goes through the Facade.
        const char* drops[] = {"Enrollment", "Offering", "Course", "Faculty", "Student"}; // [A8-Claude] tables to remove
        for (const char* name : drops) db.sqlCommand(string("DROP TABLE IF EXISTS ") + name); // [A8-Claude] drop each one

        for (size_t i = 0; i < tableCount; ++i) {                          // [A8-Claude] build the tables one by one
            // [A8-JW] Claude wrapped CREATE in a try/catch that no test could
            // reach; a failed CREATE now goes straight to main's error message.
            db.sqlCommand(setup[i].createSql);                             // [A8-Claude] CREATE TABLE through the Facade
            size_t count = loadCsv(setup[i].name, paths[i]);               // [A8-Claude] fill it from its CSV file
            cout << "Created " << setup[i].name << " and loaded " << count // [A8-Claude] one progress line per table
                 << " row(s) from " << setup[i].csvFile << ".\n";
        }
        cout << "Created and populated the five Assignment 8 tables.\n";  // [A8-Claude] all five are ready
    }
};

// [A8-Claude] Raika's ResultPrinter, changed to print the SqlResult that the
// Facade returns instead of reading an sql::ResultSet itself. The table
// layout (+---+ borders, left-aligned columns, row count) is Raika's.
class ResultPrinter {
public:
    static void print(const SqlResult& result) {
        const size_t cols = result.headers.size();               // [A8-Claude] number of columns
        vector<size_t> widths;                                   // [A7] width of each column
        for (size_t c = 0; c < cols; ++c)                        // [A8-Claude] start each width at its heading's length
            widths.push_back(result.headers[c].size());
        for (const auto& row : result.rows)                      // [A8-Claude] then widen it to fit every value
            for (size_t c = 0; c < cols; ++c)
                widths[c] = max(widths[c], row[c].size());
        auto border = [&]() {                                    // [A7] prints a +-----+-----+ line
            cout << '+';                                         // [A7] left corner
            for (size_t w : widths) cout << string(w + 2, '-') << '+'; // [A7] dashes for each column plus its padding
            cout << '\n';                                        // [A7] end of the border line
        };
        border();                                                // [A7] top border
        cout << '|';                                             // [A7] start of the heading row
        for (size_t c = 0; c < cols; ++c)                        // [A7] each heading, padded to its column width
            cout << ' ' << left << setw(static_cast<int>(widths[c])) << result.headers[c] << " |";
        cout << '\n';                                            // [A7] end of the heading row
        border();                                                // [A7] line under the headings
        for (const auto& row : result.rows) {                    // [A7] each data row
            cout << '|';                                         // [A7] start of the row
            for (size_t c = 0; c < cols; ++c)                    // [A7] each value, padded to its column width
                cout << ' ' << left << setw(static_cast<int>(widths[c])) << row[c] << " |";
            cout << '\n';                                        // [A7] end of the row
        }
        border();                                                // [A7] bottom border
        cout << result.rows.size() << " row(s).\n";              // [A7] how many rows the query returned
    }
};

// [A8-Claude] Raika's QueryRunner, changed to run everything through the
// Facade and to use the new table names.
class QueryRunner {
    MySQLFacade& db;                                             // [A8-Claude] the Facade (was sql::Connection&)

    // [A8-JW] Run a SELECT through the Facade and print its table. Claude's
    // version also printed each SQL statement; that was removed so the output
    // keeps the Assignment 7 format (number, query text, table).
    void selectAndPrint(const string& query) {
        ResultPrinter::print(db.sqlCommand(query));              // [A8-JW] run it and print the rows
    }

    // [A8-JW] Run an INSERT or UPDATE through the Facade and say how many rows
    // it changed, so a change that did nothing is visible in the output.
    void changeData(const string& query, const string& verb) {
        SqlResult result = db.sqlCommand(query);                 // [A8-JW] run the change
        cout << result.rowsChanged << " row(s) " << verb << ".\n"; // [A8-JW] e.g. "1 row(s) inserted."
    }
public:
    explicit QueryRunner(MySQLFacade& facade) : db(facade) {}    // [A8-Claude] keep the Facade

    void runAll(const string& bobZip) {
        // [A8-Claude] The query texts now match the Assignment 7 handout word for word.
        const vector<string> questions = {
            R"A7SQL(Retrieve all student information for those whose major is 'IS' from the Student table.)A7SQL",
            R"A7SQL(Retrieve the student numbers (StdNo) of students who have enrolled in more than two courses from the Enrollment table.)A7SQL",
            R"A7SQL(List the first and last names of all professors from the Faculty table who have been employed for more than 15 years as of 2025, including those hired in 2010 or earlier.)A7SQL",
            R"A7SQL(Retrieve all course numbers from the Offering table that were offered in Summer 2020.)A7SQL",
            R"A7SQL(List the first and last names of all professors from the Faculty table who live in Zip code 98114.)A7SQL",
            R"A7SQL(Retrieve the second-highest GPA from the Student table.)A7SQL",
            R"A7SQL(Retrieve the first and last names of individuals who appear in both the Student and Faculty tables.)A7SQL",
            R"A7SQL(Retrieve the student number (StdNo), first and last names, and the number of selected courses from the Student and Enrollment tables.)A7SQL",
            R"A7SQL(Retrieve the first and last names of professors, along with their salaries, for the top three highest-paid professors from the Faculty table.)A7SQL",
            R"A7SQL(Insert a junior CS student named ALICE SMITH from TOPEKA, KS, Zip 66610-1234, with student number 888-88-8888 and a GPA of 3.85 into the Student table. Then display the updated table using SELECT * FROM Student.)A7SQL",
            R"A7SQL(Retrieve all student information from the Student table for students who do not have any enrollment records in the Enrollment table.)A7SQL",
            R"A7SQL(Student BOB NORBERT has moved to Overland Park, Kansas (KS). Update the StdCity and StdZip fields in the Student table to reflect this change, and then display the updated table using SELECT * FROM Student.)A7SQL"
        };
        // [A7] Raika's SELECT statements, one per query.
        // [A8-Claude] Only the table names changed (Student7 -> Student, and so on).
        const vector<string> selects = {
            R"A8SQL(SELECT * FROM Student WHERE StdMajor = 'IS' ORDER BY StdNo)A8SQL",
            R"A8SQL(SELECT StdNo FROM Enrollment GROUP BY StdNo HAVING COUNT(DISTINCT OfferNo) > 2 ORDER BY StdNo)A8SQL",
            R"A8SQL(SELECT FacFirstName, FacLastName FROM Faculty WHERE FacHireDate < '2011-01-01' ORDER BY FacLastName, FacFirstName)A8SQL",
            R"A8SQL(SELECT DISTINCT CourseNo FROM Offering WHERE OffTerm = 'SUMMER' AND OffYear = 2020 ORDER BY CourseNo)A8SQL",
            R"A8SQL(SELECT FacFirstName, FacLastName FROM Faculty WHERE FacZipCode LIKE '98114%' ORDER BY FacLastName, FacFirstName)A8SQL",
            R"A8SQL(SELECT DISTINCT StdGPA AS SecondHighestGPA FROM Student ORDER BY StdGPA DESC LIMIT 1 OFFSET 1)A8SQL",
            R"A8SQL(SELECT DISTINCT s.StdFirstName, s.StdLastName FROM Student s INNER JOIN Faculty f ON s.StdNo = f.FacNo ORDER BY s.StdLastName, s.StdFirstName)A8SQL",
            R"A8SQL(SELECT s.StdNo, s.StdFirstName, s.StdLastName, COUNT(DISTINCT e.OfferNo) AS CoursesSelected FROM Student s LEFT JOIN Enrollment e ON s.StdNo = e.StdNo GROUP BY s.StdNo, s.StdFirstName, s.StdLastName ORDER BY s.StdNo)A8SQL",
            R"A8SQL(SELECT FacFirstName, FacLastName, FacSalary FROM Faculty ORDER BY FacSalary DESC, FacLastName, FacFirstName LIMIT 3)A8SQL",
            R"A8SQL(SELECT * FROM Student ORDER BY StdNo)A8SQL",
            R"A8SQL(SELECT s.* FROM Student s LEFT JOIN Enrollment e ON s.StdNo = e.StdNo WHERE e.StdNo IS NULL ORDER BY s.StdNo)A8SQL",
            R"A8SQL(SELECT * FROM Student ORDER BY StdNo)A8SQL"
        };
        // [A8-JW] Raika's try/catch around each query was removed: the QUERY
        // banner is printed before the query runs, so main's error message
        // already appears right under the query that failed.
        for (int i = 0; i < 12; ++i) {                                         // [A7] the twelve queries in order
            cout << "\n============================================================\n"; // [A7] separator line
            cout << "QUERY " << (i + 1) << "\n" << questions[i] << "\n";      // [A7] query number and text
            cout << "============================================================\n";   // [A7] separator line
            if (i == 9) {                                                      // [A7] query 10 adds ALICE SMITH first
                // [A7] Insert Alice only if she is not already in the table.
                // [A8-Claude] New table name, and FROM DUAL added so the
                //             WHERE NOT EXISTS also works on MySQL 5.7.
                changeData("INSERT INTO Student (StdNo, StdFirstName, StdLastName, "
                           "StdCity, StdState, StdZip, StdMajor, StdClass, StdGPA) "
                           "SELECT '888-88-8888', 'ALICE', 'SMITH', 'TOPEKA', 'KS', "
                           "'66610-1234', 'CS', 'JR', 3.85 FROM DUAL "
                           "WHERE NOT EXISTS (SELECT 1 FROM Student "
                           "WHERE StdNo = '888-88-8888')", "inserted");       // [A8-JW] reports the rows inserted
            }
            if (i == 11) {                                                     // [A7] query 12 moves BOB NORBERT first
                // [A8-JW] One UPDATE that always sets city, state and ZIP; main
                // supplies 66210 when no ZIP is typed (Claude's version left the
                // old Washington ZIP in that case). City is upper case to match
                // the rest of the data. main has checked that bobZip holds only
                // digits and one '-', so it is safe to put into the SQL text.
                changeData("UPDATE Student SET StdCity = 'OVERLAND PARK', StdState = 'KS', "
                           "StdZip = '" + bobZip + "' WHERE StdNo = '124-56-7890'", "updated"); // [A7] Bob's key is 124-56-7890
            }
            selectAndPrint(selects[i]);                                        // [A7] show the query's result table
        }
    }
};

// [A8-Claude] main takes argc/argv so it can find the program's own folder.
int main(int argc, char* argv[]) {
    try {
        // [A8-Claude] The folder part of argv[0] (for example "./"), or "" if
        // the program was started without a path.
        string programPath = (argc > 0 && argv[0] != nullptr) ? argv[0] : "";  // [A8-Claude] how the program was started
        size_t slash = programPath.find_last_of('/');                          // [A8-Claude] last '/' in that path
        string dataDir = (slash == string::npos) ? "" : programPath.substr(0, slash + 1); // [A8-Claude] the folder part

        string login, database, password;                       // [A7] the login details
        cout << "KU login ID (without 348f26_): ";              // [A7] ask for the login ID
        getline(cin, login);                                    // [A7] read it
        cout << "Assigned MySQL database name: ";               // [A7] ask for the database name
        getline(cin, database);                                 // [A7] read it
        cout << "MySQL password: " << flush;                    // [A7] ask for the password
        // [A7] Turn terminal echo off while the password is typed (only when
        // the program is run from a real terminal, as on the cycle servers).
        termios oldSettings;                                    // [A7] the terminal settings to restore later
        bool hidden = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &oldSettings) == 0; // [A7] is input a terminal?
        if (hidden) {                                           // [A7] yes: hide what is typed
            termios newSettings = oldSettings;                  // [A7] copy the current settings
            newSettings.c_lflag &= ~ECHO;                       // [A7] switch echo off in the copy
            tcsetattr(STDIN_FILENO, TCSANOW, &newSettings);     // [A7] apply the copy
        }
        getline(cin, password);                                 // [A7] read the password
        if (hidden) {                                           // [A7] echo was switched off
            tcsetattr(STDIN_FILENO, TCSANOW, &oldSettings);     // [A7] turn echo back on
            cout << '\n';                                       // [A7] move past the hidden password line
        }
        if (login.empty() || database.empty() || password.empty()) { // [A7] all three are required
            cerr << "Login ID, database name, and password are required.\n"; // [A7] explain what is missing
            return 1;                                           // [A7] stop with an error code
        }
        // [A8-Claude] Build the Facade, which connects to mysql.eecs.ku.edu
        // (this was Raika's DatabaseConnection). The 348f26_ prefix is Raika's.
        MySQLFacade db("348f26_" + login, password, database);

        // [A7] The assignment does not give Bob's new ZIP code, so ask for one.
        // [A8-JW] Pressing Enter now uses 66210, an Overland Park ZIP code, so
        //         query 12 always updates StdZip as the query asks.
        string bobZip;                                          // [A7] Bob's new ZIP code
        cout << "New ZIP for BOB NORBERT in Overland Park, KS (press Enter for 66210): "; // [A8-JW] prompt names the default
        getline(cin, bobZip);                                   // [A7] read it
        if (bobZip.empty()) bobZip = "66210";                   // [A8-JW] use the default ZIP
        auto isDigit = [](char c) { return c >= '0' && c <= '9'; };          // [A7] true for '0' to '9'
        bool validZip = bobZip.size() == 5 || bobZip.size() == 10;           // [A8-JW] 5 digits, or 5 + '-' + 4 (never empty now)
        if (validZip) {                                                       // [A7] check each character
            for (size_t i = 0; i < bobZip.size(); ++i) {                      // [A7] every position
                if (i == 5 && bobZip.size() == 10) {                          // [A7] position 5 of a ZIP+4
                    if (bobZip[i] != '-') validZip = false;                   // [A7] must be the dash
                } else if (!isDigit(bobZip[i])) validZip = false;             // [A7] every other position is a digit
            }
        }
        if (!validZip) {                                                      // [A7] reject a bad ZIP
            cerr << "Enter a 5-digit or ZIP+4 code, or press Enter for 66210.\n"; // [A8-JW] message mentions the default
            return 1;                                                         // [A7] stop with an error code
        }
        TableManager tables(db, dataDir);                       // [A8-JW] gets the Facade and the program's folder
        tables.recreateTables();                                // [A8-Claude] build the tables from the CSV files
        QueryRunner runner(db);                                 // [A8-Claude] gets the Facade
        runner.runAll(bobZip);                                  // [A7] run the twelve queries
        cout << "\nAll 12 queries completed.\n";                // [A7] completion message
        return 0;                                               // [A7] success
    } catch (const sql::SQLException& e) {                      // [A7] errors reported by the MySQL server
        cerr << "MySQL error: " << e.what() << " (error code "  // [A7] the server's message
             << e.getErrorCode() << ")\n";                      // [A7] and its error number
    } catch (const exception& e) {                              // [A7] other errors (now also CSV file errors)
        cerr << "Error: " << e.what() << '\n';                  // [A7] print the message
    }
    return 1;                                                   // [A7] reached only after an error
}
