#include "database/database.h"

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

#include "SQLParser.h"
#include "binder/binder.h"

namespace minirel {

namespace {

// Returns a new directory name for a database's files. 
// Each Database object has its own directory.
std::filesystem::path new_directory() {
  static std::atomic<int> counter{0};
  return std::filesystem::temp_directory_path() /
         ("minirel." + std::to_string(::getpid()) + "." +
          std::to_string(counter++));
}

// If `sql` starts with the keyword EXPLAIN, this function removes it and returns true.
// (The SQL parser does not know about EXPLAIN.)
bool strip_explain(std::string& sql) {
  const std::string_view keyword = "explain";
  std::size_t start = 0;
  while (start < sql.size() && std::isspace(static_cast<unsigned char>(sql[start]))) {
    ++start;
  }
  const std::size_t end = start + keyword.size();
  if (end >= sql.size() || !names_equal(sql.substr(start, keyword.size()), keyword) ||
      !std::isspace(static_cast<unsigned char>(sql[end]))) {
    return false;
  }
  sql.erase(0, end);
  return true;
}

// Returns a copy of `sql` with all comments replaced by spaces.
std::string blank_comments(std::string sql) {
  bool in_string = false;
  bool in_comment = false;
  for (std::size_t i = 0; i < sql.size(); ++i) {
    if (sql[i] == '\n') {
      in_comment = false;
    } else if (in_comment) {
      sql[i] = ' ';
    } else if (sql[i] == '\'') {
      in_string = !in_string;
    } else if (!in_string && sql[i] == '-' && i + 1 < sql.size() && sql[i + 1] == '-') {
      in_comment = true;
      sql[i] = ' ';
    }
  }
  return sql;
}

void parse(const std::string& sql, hsql::SQLParserResult& parsed) {
  hsql::SQLParser::parse(blank_comments(sql), &parsed);
  if (!parsed.isValid()) {
    throw QueryError(Status::ParseError,
                     std::string(parsed.errorMsg()) + " (line " +
                         std::to_string(parsed.errorLine() + 1) + ", column " +
                         std::to_string(parsed.errorColumn() + 1) + ")");
  }
}

const hsql::SelectStatement& single_select(const hsql::SQLParserResult& parsed) {
  if (parsed.size() != 1 || !parsed.getStatement(0)->isType(hsql::kStmtSelect)) {
    throw QueryError(Status::NotSupported, "expected a single SELECT statement");
  }
  return static_cast<const hsql::SelectStatement&>(*parsed.getStatement(0));
}

}  // namespace

// ===== QueryResult =====

std::size_t QueryResult::num_rows() const {
  std::size_t n = 0;
  for (const Batch& batch : batches) n += batch.num_rows();
  return n;
}

std::vector<Row> QueryResult::rows() const {
  std::vector<Row> rows;
  rows.reserve(num_rows());
  for (const Batch& batch : batches) {
    for (std::size_t i = 0; i < batch.num_rows(); ++i) rows.push_back(batch.row(i));
  }
  return rows;
}

std::string QueryResult::to_string() const {
  if (schema.num_columns() == 0) return message.empty() ? "" : message + "\n";

  // Format every value first, to find out how wide each column has to be.
  std::vector<std::vector<std::string>> cells;
  std::vector<std::size_t> widths;
  for (const Column& column : schema.columns()) widths.push_back(column.name.size());
  for (const Row& row : rows()) {
    std::vector<std::string> line;
    for (std::size_t i = 0; i < row.size(); ++i) {
      line.push_back(row[i].to_string());
      widths[i] = std::max(widths[i], line.back().size());
    }
    cells.push_back(std::move(line));
  }

  auto format_line = [&](const std::vector<std::string>& line) {
    std::string text;
    for (std::size_t i = 0; i < line.size(); ++i) {
      if (i > 0) text += " | ";
      // Numbers are right-aligned and strings are left-aligned.
      const std::string padding(widths[i] - line[i].size(), ' ');
      text += schema.column(i).type == TypeId::Varchar ? line[i] + padding
                                                       : padding + line[i];
    }
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text + "\n";
  };

  std::vector<std::string> header;
  for (const Column& column : schema.columns()) header.push_back(column.name);
  std::string text = format_line(header);
  for (std::size_t i = 0; i < widths.size(); ++i) {
    if (i > 0) text += "-+-";
    text.append(widths[i], '-');
  }
  text += "\n";
  for (const std::vector<std::string>& line : cells) text += format_line(line);
  text += "(" + std::to_string(cells.size()) + (cells.size() == 1 ? " row)" : " rows)") +
          "\n";
  return text;
}

// ===== Database =====

Database::Database(std::shared_ptr<BufferManager> buf_mgr)
    : buf_mgr_(std::move(buf_mgr)), catalog_(buf_mgr_, new_directory()) {}

Status Database::execute(const std::string& sql, QueryResult& result) {
  result = QueryResult{};
  try {
    std::string text = sql;
    const bool explain = strip_explain(text);
    hsql::SQLParserResult parsed;
    parse(text, parsed);
    const Binder binder(catalog_);

    for (const hsql::SQLStatement* statement : parsed.getStatements()) {
      result = QueryResult{};
      switch (statement->type()) {
        case hsql::kStmtSelect: {
          const auto& select = static_cast<const hsql::SelectStatement&>(*statement);
          const LogicalPlanPtr logical = binder.bind_select(select);
          const PhysicalPlanPtr physical = Optimizer().optimize(logical);
          if (explain) {
            result.message = "Logical plan:\n" + logical->to_string() +
                             "\nPhysical plan:\n" + physical->to_string();
            break;
          }
          if (Status s = run(physical, result); s != Status::Ok) return s;
          break;
        }
        case hsql::kStmtCreate: {
          const auto& create = static_cast<const hsql::CreateStatement&>(*statement);
          const Schema schema = binder.bind_create(create);
          Table* table = nullptr;
          Status s = catalog_.create_table(create.tableName, schema, table);
          if (s == Status::TableExists && create.ifNotExists) s = Status::Ok;
          if (s != Status::Ok) {
            result.message = "could not create table " +
                             std::string(create.tableName) + ": " +
                             std::string(to_string(s));
            return s;
          }
          result.message = "Created table " + std::string(create.tableName);
          break;
        }
        case hsql::kStmtInsert: {
          const auto& insert = static_cast<const hsql::InsertStatement&>(*statement);
          Table* table = catalog_.get_table(insert.tableName);
          if (table == nullptr) {
            throw QueryError(Status::TableNotFound,
                             "no table called " + std::string(insert.tableName));
          }
          const Row row = binder.bind_insert(insert, *table);
          if (Status s = table->append_row(*buf_mgr_, row); s != Status::Ok) {
            result.message = "could not insert the row: " + std::string(to_string(s));
            return s;
          }
          result.message = "Inserted 1 row";
          break;
        }
        case hsql::kStmtImport: {
          const auto& import = static_cast<const hsql::ImportStatement&>(*statement);
          const std::string path = import.filePath;
          if (import.whereClause != nullptr) {
            throw QueryError(Status::NotSupported, "COPY ... WHERE is not supported");
          }
          char delimiter = '|';
          if (path.size() >= 4 && names_equal(path.substr(path.size() - 4), ".csv")) {
            delimiter = ',';
          }
          if (import.csv_options != nullptr && import.csv_options->delimiter != nullptr) {
            const std::string_view given = import.csv_options->delimiter;
            if (given.size() != 1) {
              throw QueryError(Status::NotSupported,
                               "a delimiter that is not a single character is not supported");
            }
            delimiter = given[0];
          }
          if (Status s = import_file(import.tableName, path, delimiter, result);
              s != Status::Ok) {
            return s;
          }
          break;
        }
        default:
          throw QueryError(Status::NotSupported,
                           "this kind of statement is not supported");
      }
    }
  } catch (const QueryError& error) {
    result = QueryResult{};
    result.message = error.what();
    return error.status();
  }
  return Status::Ok;
}

Status Database::import_file(const std::string& table_name, const std::string& path,
                             char delimiter, QueryResult& result) {
  result = QueryResult{};
  Table* table = catalog_.get_table(table_name);
  if (table == nullptr) {
    result.message = "no table called " + table_name;
    return Status::TableNotFound;
  }
  std::ifstream file(path);
  if (!file) {
    result.message = "cannot open " + path;
    return Status::BadFile;
  }

  const Schema& schema = table->schema();
  Batch batch(schema);
  std::size_t num_rows = 0;
  std::size_t line_number = 0;
  auto fail = [&](const std::string& problem) {
    result.message = path + ", line " + std::to_string(line_number) + ": " + problem;
    return Status::InvalidArgument;
  };

  // Rows are appended to the table a batch at a time.
  auto flush = [&]() {
    const Status s = table->append(*buf_mgr_, batch);
    if (s != Status::Ok) {
      result.message = "could not append to table " + table->name() + ": " +
                       std::string(to_string(s));
    }
    num_rows += batch.num_rows();
    batch.clear();
    return s;
  };

  std::string line;
  while (std::getline(file, line)) {
    ++line_number;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;

    std::size_t begin = 0;
    for (std::size_t column = 0; column < schema.num_columns(); ++column) {
      if (begin > line.size()) return fail("not enough values");
      std::size_t end = line.find(delimiter, begin);
      if (end == std::string::npos) end = line.size();
      const std::string text = line.substr(begin, end - begin);
      begin = end + 1;

      const Column& info = schema.column(column);
      char* parsed_end = nullptr;
      switch (info.type) {
        case TypeId::Integer:
          batch.column(column).ints().push_back(std::strtoll(text.c_str(), &parsed_end, 10));
          break;
        case TypeId::Double:
          batch.column(column).doubles().push_back(std::strtod(text.c_str(), &parsed_end));
          break;
        case TypeId::Varchar:
          if (text.size() > info.length) {
            return fail("'" + text + "' is too long for column " + info.name);
          }
          batch.column(column).strings().push_back(text);
          break;
      }
      
      if (info.type != TypeId::Varchar &&
          (text.empty() || parsed_end != text.c_str() + text.size())) {
        return fail("'" + text + "' is not a valid " +
                    std::string(to_string(info.type)) + " for column " + info.name);
      }
    }
    if (begin <= line.size()) return fail("too many values");

    if (batch.full()) {
      if (Status s = flush(); s != Status::Ok) return s;
    }
  }
  if (Status s = flush(); s != Status::Ok) return s;

  result.message = "Copied " + std::to_string(num_rows) +
                   (num_rows == 1 ? " row" : " rows") + " into " + table->name();
  return Status::Ok;
}

LogicalPlanPtr Database::logical_plan(const std::string& sql) const {
  hsql::SQLParserResult parsed;
  parse(sql, parsed);
  return Binder(catalog_).bind_select(single_select(parsed));
}

PhysicalPlanPtr Database::physical_plan(const std::string& sql) const {
  return Optimizer().optimize(logical_plan(sql));
}

Status Database::run(const PhysicalPlanPtr& plan, QueryResult& result) {
  result = QueryResult{};
  result.schema = plan->schema();

  auto fail = [&](Status status, const std::string& message) {
    result.batches.clear();
    result.message = message;
    return status;
  };

  try {
    const std::unique_ptr<Executor> executor = create_executor(context(), plan);
    if (Status s = executor->init(); s != Status::Ok) {
      return fail(s, "init() failed: " + std::string(to_string(s)));
    }
    while (true) {
      Batch batch;
      if (Status s = executor->next(batch); s != Status::Ok) {
        return fail(s, "next() failed: " + std::string(to_string(s)));
      }
      if (batch.empty()) break;
      if (!batch.matches(plan->schema())) {
        return fail(Status::InvalidBatch,
                    "the batch returned by next() does not have the columns of "
                    "the executor's output schema " + plan->schema().to_string());
      }
      if (batch.num_rows() > BATCH_SIZE) {
        return fail(Status::InvalidBatch,
                    "next() returned a batch with " +
                        std::to_string(batch.num_rows()) +
                        " rows, which is more than BATCH_SIZE");
      }
      result.batches.push_back(std::move(batch));
    }
  } catch (const QueryError& error) {
    return fail(error.status(), error.what());
  }
  return Status::Ok;
}

}  // namespace minirel
