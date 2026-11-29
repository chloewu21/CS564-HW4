#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "catalog/schema.h"
#include "common/batch.h"
#include "common/status.h"
#include "storage/buffer_manager.h"
#include "storage/file.h"

namespace minirel {

/**
 * @brief The largest length a Varchar column of a table can be declared with.
 */
inline constexpr std::size_t MAX_VARCHAR_LENGTH = 255;

/**
 * @brief The header at the start of every data page of a table.
 */
struct ColumnPageHeader {
  int next_page;   // next page of the same column, or INVALID_PAGE_NO
  int num_values;  // number of values stored on this page
};

/**
 * @brief A table stored in a column-oriented File (see file.h).
 *
 * Each column of the table is stored in its own chain of data pages. A data
 * page starts with a small header (ColumnPageHeader), which is followed by
 * the column's values stored one after the other. Below is the layout of a
 * data page.
 *
 *     [ next_page (int) | num_values (int) | value 0 | value 1 | value 2 | ... ]
 *
 * `next_page` is the number of the next page of the same column, or
 * INVALID_PAGE_NO if this page is the column's last page. Every value of a
 * column is the same number of bytes. An Integer or a Double takes up 8 bytes,
 * and a VARCHAR(n) takes up `n` bytes (shorter strings are padded with zero
 * bytes). The i-th row of the table is made up of the i-th value of every
 * column.
 */
class Table {
 public:
  /**
   * @brief Creates a new, empty table that is stored in a new file at `path`.
   * On success, `table` contains the new table.
   *
   * This function returns InvalidArgument if the schema has no columns, or
   * has a Varchar column whose length is 0 or greater than
   * MAX_VARCHAR_LENGTH. It also propagates any errors returned by
   * File::create. It returns Ok on success.
   *
   * @param path Path of the file that stores the table
   * @param name Name of the table
   * @param schema Schema of the table
   * @param table The newly created table
   * @return Status
   */
  [[nodiscard]] static Status create(const std::string& path, std::string name,
                                     Schema schema, std::unique_ptr<Table>& table);

  // Getter functions for the name, schema, and number of rows of the table.
  const std::string& name() const { return name_; }
  const Schema& schema() const { return schema_; }
  std::size_t num_rows() const { return num_rows_; }

  /**
   * @brief Returns the file that stores the table.
   */
  File* file() { return &file_; }

  /**
   * @brief Returns the number of bytes one value of column `column` takes up
   * on a page. Throws std::out_of_range if `column` is not a column of this
   * table.
   */
  std::size_t value_size(std::size_t column) const;

  /**
   * @brief Returns the number of values of column `column` that fit on one
   * page. Narrow columns fit more values on a page than wide columns, so
   * they need fewer pages. Throws std::out_of_range if `column` is not a
   * column of this table.
   */
  std::size_t values_per_page(std::size_t column) const;

  /**
   * @brief Appends every row of `rows` to the end of the table.
   *
   * This function returns InvalidArgument if the columns of `rows` do not match
   * the table's schema or if a string is longer than its column allows. It also
   * propagates any errors returned by the buffer manager or the file. It returns Ok on success.
   *
   * @param buf_mgr Buffer manager used to access the table's pages
   * @param rows Rows to be appended
   * @return Status
   */
  [[nodiscard]] Status append(BufferManager& buf_mgr, const Batch& rows);

  /**
   * @brief Appends a single row to the end of the table.
   *
   * This function returns InvalidArgument if `row` does not match the table's schema,
   * or if a string is longer than its column allows. It also propagates any errors
   * returned by the buffer manager or the file. It returns Ok on success.
   *
   * @param buf_mgr Buffer manager used to access the table's pages
   * @param row Row to be appended
   * @return Status
   */
  [[nodiscard]] Status append_row(BufferManager& buf_mgr, const Row& row);

  /**
   * @brief Returns the header of `page`, which must be a data page of a
   * table. The header says how many values are stored on the page, and
   * the page number of the next page of the same column.
   *
   * @param page Data page to read the header of
   * @return ColumnPageHeader
   */
  static ColumnPageHeader read_page_header(const Page& page);

  /**
   * @brief Copies values out of `page` into a column vector. `page` must be a
   * data page of column `column` of this table. This function appends `count` values,
   * starting with value number `first`, to the end of `out`, in the order they are stored in.
   *
   * This function returns InvalidArgument if `column` is not a column of this table, 
   *if `out` does not have the column's type, or if the page does not hold the values
   * numbered `first` to `first + count - 1`. It returns Ok on success.
   *
   * @param column Index of the column that the page belongs to
   * @param page Data page to copy the values from
   * @param first Number of the first value to copy
   * @param count Number of values to copy
   * @param out Column vector that the values are appended to
   * @return Status
   */
  [[nodiscard]] Status read_page_values(std::size_t column, const Page& page,
                                        std::size_t first, std::size_t count,
                                        ColumnVector& out) const;

 private:
  // Constructs a table that is stored in `file`. You should not use this constructor directly,
  // and instead use Table::create to create Table instances.
  Table(std::string name, Schema schema, File file)
      : name_(std::move(name)), schema_(std::move(schema)), file_(std::move(file)) {}

  // Appends `values` to the end of column `column` of the table.
  Status append_column(BufferManager& buf_mgr, std::size_t column,
                       const ColumnVector& values);

  std::string name_;
  Schema schema_;
  File file_;
  std::size_t num_rows_ = 0;  // number of rows that have been appended to the table
};

}  // namespace minirel
