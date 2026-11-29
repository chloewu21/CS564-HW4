#include "database/tpch.h"

#include <fstream>
#include <sstream>

namespace minirel {

Status load_tpch(Database& db, const std::string& directory, QueryResult& result) {
  // Create the tables.
  const std::string schema_path = directory + "/schema.sql";
  std::ifstream schema_file(schema_path);
  if (!schema_file) {
    result = QueryResult{};
    result.message = "cannot open " + schema_path;
    return Status::BadFile;
  }
  std::ostringstream schema;
  schema << schema_file.rdbuf();
  if (Status s = db.execute(schema.str(), result); s != Status::Ok) return s;

  // Fill them.
  std::string summary;
  for (const char* table : {"nation", "customer", "orders", "lineitem"}) {
    const std::string path = directory + "/" + table + ".tbl";
    if (Status s = db.import_file(table, path, '|', result); s != Status::Ok) {
      return s;
    }
    summary += result.message + "\n";
  }
  result.message = summary;
  return Status::Ok;
}

}  // namespace minirel
