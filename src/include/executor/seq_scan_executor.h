#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "executor/executor.h"
#include "storage/table.h"

namespace minirel {

/**
 * @brief Implementation of the sequential scan executor, which reads the rows of a table
 * from disk and applies an optional filter. This executor does not have children, so it 
 * does not have any input rows. Its physical plan node (PhysicalSeqScan) contains the table 
 * the executor should read (`table`) and the filter expression it uses (`predicate`).
 *
 * The output of the sequential scan executor is batches of rows that contain the table data.
 * The schema of the output matches the schema of the table. Additionally, all the output rows
 * satisfy the predicate expression if the plan has one (i.e., the predicate is not null). If the 
 * plan has no predicate (i.e., the predicate is null), the output contains all the rows 
 * of the table. The i-th column of the output holds the values of the i-th column of the
 * table, and the rows of the output are in the same order as the rows of the table. A row 
 * satisfies the predicate if the predicate evaluates to an Integer that is not 0 for this row.
 *
 * The table is stored in a column-oriented file (see table.h and file.h). You should
 * familiarize yourself with the API of the Table and File classes, as you will use these
 * to read the table's data pages. Additionally, the scan should read every data page
 * through the buffer manager of the executor context (`context_.buffer_manager`), and
 * never with File::read_page. It should also unpin a page once it has copied
 * the values that it needs out of the page. The scan does not modify the pages that it
 * reads, so it should not mark a page as dirty when it unpins it. The scan should have
 * at most one page pinned at a time, so that it works with a buffer pool of any size
 * (e.g., a buffer pool that has a single frame). It should have no pages pinned when
 * init() or next() returns (including when they return an error).
 */
class SeqScanExecutor : public Executor {
 public:
  /**
   * @brief Constructor.
   *
   * @param context Context of the executor
   * @param plan Plan of the scan
   */
  SeqScanExecutor(ExecutorContext context,
                  std::shared_ptr<const PhysicalSeqScan> plan);

  // Functions that you must implement for the sequential scan executor.

  /**
   * @brief Initializes the executor so that it is ready to read the table. You can assume
   * that this function is called before the first call to next(). This function should reset
   * a scan. In other words, it should set state appropriately so that the next call to next() 
   * reads the table from its first row.
   *
   * This function can be called again at any time (e.g., after next() has produced only
   * a part of the output, or after it has produced all of it). Rows can be added to the
   * table between two scans, so this function should not rely information based on what
   * the scan read before this call. The calls to next() that follow should return every
   * row that is in the table, starting from the first row. You can assume that the table 
   * does not change between a call to this function and the calls to next() that follow it.
   * 
   * You can use Table::file() to get the File instance of the table that the scan is reading. 
   * Additionally, you can use File::get_first_page to get the first page of column data of the table.
   *
   * This function should propagate any errors returned by File::get_first_page. It
   * should return Ok on success.
   *
   * @return Status
   */
  [[nodiscard]] Status init() override;

  /** 
   * @brief This function returns the next batch of the scan's output, and is typically run 
   * in a loop to extract the table data from the executor. You can assume that init() is
   * called before the first call to this function. This function should read the next
   * rows of the table and keep the rows that satisfy the predicate of the plan, until it
   * has BATCH_SIZE rows or it reaches the end of the table. If the plan has no
   * predicate, it should keep every row that it reads. On success, `batch` contains the
   * next BATCH_SIZE rows of the output, or all of the rows that are left if there are fewer.
   * These rows are in the same order as in the table. The previous contents of `batch` should
   * be discarded.
   *
   * Since this function is typically called in a loop, it should continue from where the previous
   * call to next() stopped. In other words, it should set state appropriately so that the next 
   * call to next() reads the table from the row after the last row that this call read. A
   * batch can end in the middle of a data page, and at a different place in each column. The
   * number of values on a data page is different for each column (see Table::values_per_page),
   * so a batch can need the values of many data pages of one column and of a part of a single
   * data page of another column. In your implementation, you should consider that the data is 
   * stored in a columnar format. This means that instead of reading rows one at a time, you should 
   * read the values of each column and then combine them into a batch of rows.
   *
   * An empty batch signals that the scan has no more rows. If some of the rows that
   * were read do not satisfy the predicate, this function should iterate through more rows of the
   * table until it has accumulated BATCH_SIZE rows or it reaches the end of the table. In other
   * words, every batch except the last one should have exactly BATCH_SIZE rows, with or without
   * a predicate. If the scan has no rows left (e.g., the table has no rows, or none of the rows
   * that are left satisfy the predicate), we should return an empty batch with the output schema
   * of the executor. Once this function has returned an empty batch, it should keep returning
   * empty batches until init() is called again.
   *
   * You should utilize the buffer manager (from ExecutorContext) to interact with the data pages. 
   * Additionally, you can use the Table API to read in page headers and page values. Since the 
   * predicate is an Expression instance (predicate is a member of PhysicalSeqScan instance), you 
   * can use Expression::evaluate to apply the predicate to a batch of rows. The predicate returns
   * an Integer for each row of the batch. A row satisfies the predicate if this Integer is not 0. 
   * Lastly, in order to append rows to the output batch, you can use Batch::append_row and other 
   * Batch API functions.
   *
   * This function should propagate any errors returned by the buffer manager or by
   * Table::read_page_values. It should return such an error right away, without reading
   * more pages. If Table::read_page_values returns an error, the page should still be
   * unpinned before this function returns. It should return Ok on success.
   *
   * @param batch Batch that the next rows of the output are written to
   * @return Status
   */
  [[nodiscard]] Status next(Batch& batch) override;

 private:
  // The physical plan node of the scan.
  std::shared_ptr<const PhysicalSeqScan> plan_;
  std::size_t next_row_ = 0;
  std::vector<int> col_page_numbers_;
};

}  // namespace minirel
