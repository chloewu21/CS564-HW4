#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/schema.h"
#include "common/status.h"
#include "storage/buffer_manager.h"
#include "storage/table.h"

namespace minirel {

/**
 * @brief Keeps the state of the database engine (mainly table metadata).
 *
 * Every table is stored in its own file inside the catalog's directory. The
 * catalog itself is kept only in memory, so the tables (and their files) are
 * deleted when the catalog is destroyed.
 */
class Catalog {
 public:
  /**
   * @brief Constructs an empty catalog that stores its tables in
   * `directory`. The directory is created if it does not exist, and is
   * deleted when the catalog is destroyed.
   *
   * @param buf_mgr Buffer manager used to access the tables' pages
   * @param directory Directory that the tables' files are stored in
   */
  Catalog(std::shared_ptr<BufferManager> buf_mgr, std::filesystem::path directory);

  /**
   * @brief Catalog destructor.
   */
  ~Catalog();

  Catalog(const Catalog&) = delete;
  Catalog& operator=(const Catalog&) = delete;

  /**
   * @brief Creates a new, empty table. On success, `table` points to the
   * new table object.
   *
   * This function returns TableExists if there is already a table called
   * `name` (ignoring upper and lower case). It also propagates any errors
   * returned by Table::create. It returns Ok on success.
   *
   * @param name Name of the table
   * @param schema Schema of the table
   * @param table Pointer to the newly created table
   * @return Status
   */
  [[nodiscard]] Status create_table(const std::string& name, const Schema& schema,
                                    Table*& table);

  /**
   * @brief Returns the table called `name` (not case-sensitive),
   * or nullptr if there is no such table.
   */
  Table* get_table(std::string_view name) const;

  /**
   * @brief Returns the names of all tables, in the order they were created.
   */
  std::vector<std::string> table_names() const;

 private:
  std::shared_ptr<BufferManager> buf_mgr_;
  std::filesystem::path directory_;
  std::vector<std::unique_ptr<Table>> tables_;
};

}  // namespace minirel
