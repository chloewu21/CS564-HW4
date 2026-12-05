#pragma once

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <vector>

#include "executor/executor.h"

namespace minirel {

/**
 * @brief Implementation of the hash join executor, which computes an inner join of its
 * children with the hash join algorithm. This executor has two children, which produce
 * the left and right input rows of the join. Its physical plan node (PhysicalHashJoin)
 * contains the join key expressions of the left child (`left_keys`) and the join key
 * expressions of the right child (`right_keys`).
 *
 * The output of the hash join executor is batches of rows that contain a left row
 * combined with a right row. The schema of the output matches the schema of the left
 * child followed by the schema of the right child. The output has one row for each pair
 * of a left row and a right row that have the same join key. The plan node stores
 * expressions that can extract the join keys from an input batch of the left or right
 * child. Each expression in `left_keys` evaluates to one value of the join key of a left
 * row, and each expression in `right_keys` evaluates to one value of the join key of a
 * right row. Two rows have the same join key if all of these values are equal. For
 * example, a join of the `Students` and `Roster` tables on 
 * `Students.student_id = Roster.student_id` can be represented as a hash join with one join key
 * expression for each child. `left_keys` holds an expression that references the student_id
 * column of `Students`, and `right_keys` holds an expression that references the student_id column
 * of `Roster`, so the join key of each row is its student_id value. If the plan has no keys, 
 * every row has the same (empty) join key, so the output is the cross product of the two
 * children. The rows of the output can be in any order.
 *
 * The hash join algorithm has two phases. In the build phase, the executor reads every row
 * of the right child and stores the right child's join keys in a hash table. The table
 * maps a join key to the rows that have this key. In the probe phase, the executor reads
 * the rows of the left child. For each left row, it looks up the row's join key in the
 * hash table, and it outputs the left row combined with each right row that has the same join key.
 *
 * One batch of the left child can join with more than BATCH_SIZE right
 * rows. In fact, even a single row from the left child can join with more than BATCH_SIZE
 * right rows (assuming they all have the same join key). As a result, the output batch can have
 * BATCH_SIZE rows before the join has processed every row of the current batch of the left
 * child, or every matching right row of a single left row. This state must be handled 
 * appropriately by the hash join executor.
 *
 * You should familiarize yourself with the Expression and Batch class APIs and the Row type 
 * (see expression.h, batch.h and types.h), as you will use these to evaluate the join keys, 
 * to build the hash table and to build the output batches. 
 */
class HashJoinExecutor : public Executor {
 public:
  /**
   * @brief Constructor.
   *
   * @param context Context of the executor
   * @param plan Plan of the hash join
   * @param left Executor that produces the left input rows
   * @param right Executor that produces the right input rows
   */
  HashJoinExecutor(ExecutorContext context,
                   std::shared_ptr<const PhysicalHashJoin> plan,
                   std::unique_ptr<Executor> left, std::unique_ptr<Executor> right);

  // Functions that you must implement for the hash join executor.

  /**
   * @brief Initializes the hash join executor. You can assume that this function is called 
   * before the first call to next(). This function should reset the join executor. In other
   * words, it should set state appropriately so that the next call to next() produces the 
   * output of the join again, starting from its first row. This function is responsible for 
   * initializing its child executors, so it should call init() on each child (`left_` and `right_`).
   * 
   * This function should propagate any errors returned by init() of its children or by any other
   * operations that it performs. It should return Ok on success.
   *
   * @return Status
   */
  [[nodiscard]] Status init() override;

  /**
   * @brief This function returns the next batch of the join's output, and is typically
   * run in a loop to extract all the output rows from the hash join executor. You can
   * assume that init() is called before the first call to this function. On success,
   * `batch` contains the next BATCH_SIZE rows of the output, or all of the rows that are
   * left if there are fewer. Each row holds the values of a left row followed by the
   * values of a right row with the same join key. Across all of the calls to this
   * function, the output should contain each pair of a left row and a right row that
   * have the same join key exactly once (e.g., if two left rows and three right rows
   * have the same join key, the output has six rows accounting for them). 
   *
   * We detail the specifications of the build phase and probe phase of the hash join
   * algorithm below. The build phase should run once after each call to init(), before
   * the join produces its first output row. You can run it in init() or in the first call
   * of next(). In the build phase, the executor should read every row of the
   * right child and store it in a hash table that maps a join key to the right rows that
   * have this key. Several right rows can have the same join key. You can use a 
   * std::unordered_map as the representation of the hash table, and you can use the Row 
   * type as the key of the map (see RowHash in types.h).
   *
   * When building (and probing) the hash table, keep in mind that a join key can have
   * multiple values. `left_keys` and `right_keys` have the same number of expressions,
   * and a join key has one value for each expression. When we evaluate the i-th
   * expression of `right_keys` on a batch of the right child, we get the i-th value of
   * the join key of every row in the batch. We can then combine the values that belong
   * to one row into a `Row`, which can be used as the key of the hash table (see the
   * example below). The same applies to the left child and `left_keys` in the probe
   * phase. The i-th expression of `left_keys` corresponds to the i-th expression of
   * `right_keys`, so a left row and a right row have the same join key if their i-th
   * values are equal for every i.
   * 
   * After the build phase is complete, we run the probe phase. In the probe phase, 
   * the executor should take the left child's input batches, and for each row in the batch,
   * it should look up the row's join key in the hash table. If the key is not in the table, 
   * the row should be skipped. If the row's join key is in the table, the executor should 
   * produce one output row for each right row that this left row's join key maps to.
   *
   * Since this function is typically called in a loop, it should continue from where
   * the previous call to next() stopped. In other words, it should set state
   * appropriately so that the next call to next() starts with the output row after the
   * last row that this call produced. A batch of the output can end in the middle of a
   * batch of the left child, and in the middle of the matching right rows of a single
   * left row (e.g., when one left row has more than BATCH_SIZE matching right rows).
   * This state must be handled by the hash join executor.
   * 
   * The hash join should read in enough batches of the left child to produce a full output
   * batch of size BATCH_SIZE until the left child has no more matching rows. This may 
   * require reading in several batches of the left child during the one call to next().
   * If the join has no rows left (e.g., one of the children produces no rows, or no
   * left row and right row have the same join key), we should return an empty batch
   * with the output schema of the executor. Once this function has returned an empty
   * batch, it should keep returning empty batches until init() is called again.
   *
   * In the executor, the join keys are represented as Expression instances. This may be
   * confusing, because join keys should be tuples of values instead of expressions. We
   * provide a small example to clarify this. Consider a join of the `Students(student_id, name, university_id)`
   * and `Roster(class_id, class_name, student_id, university_id)` tables on 
   * `Students.student_id = Roster.student_id AND Students.university_id = Roster.university_id`. 
   * 
   * First, the join key expressions are:
   *    left_keys = [Column reference: Students.student_id, Column reference: Students.university_id]
   *    right_keys = [Column reference: Roster.student_id, Column reference: Roster.university_id]
   * 
   * Now, let's take this small dataset:
   * 
   *    Students table:
   *    student_id    name    university_id
   *    7             Alice   1
   *    9             Bob     2
   *
   *    Roster table:
   *    class_id    class_name    student_id    university_id
   *    101         Math           7        1
   *    101         Math           9        2
   *    202         Science        7        3
   *    
   * We will now evaluate the join key expressions on the left and right tables. In code, we can do this 
   * by using Expression::evaluate on each expression of `left_keys` and `right_keys` on the left and right child
   * batches. These expressions will return ColumnVectors of values.
   *
   *    Result of evaluating left_keys[0] on the left table   [7, 9]
   *    Result of evaluating left_keys[1] on the left table [1, 2]
   *    Result of evaluating right_keys[0] on the right table [7, 9, 7]
   *    Result of evaluating right_keys[1] on the right table [1, 2, 3]
   *
   * We can then construct the join key of each row of the left and right tables by combining that
   * row's value from each of these ColumnVectors. In code, we can do this by calling ColumnVector::get
   * on each of these ColumnVectors to extract the row's values.
   * 
   *    Students table join keys: [(7, 1), (9, 2)]
   *    Roster table join keys: [(7, 1), (9, 2), (7, 3)]
   * 
   * You should familiarize yourself with the Expression and Batch APIs and the Row type
   * (see expression.h, batch.h and types.h), as you will use these to evaluate the join
   * keys expressions, construct the join keys (see ColumnVector::get), build the hash 
   * table, and build the output batches.
   *
   * This function should propagate any errors returned by next() of a child. It should
   * return Ok on success.
   *
   * @param batch Batch that the next rows of the output are written to
   * @return Status
   */
  [[nodiscard]] Status next(Batch& batch) override;

 private:
  // The physical plan node of the hash join.
  std::shared_ptr<const PhysicalHashJoin> plan_;

  // The left and right child executors.
  std::unique_ptr<Executor> left_;
  std::unique_ptr<Executor> right_;

  std::unordered_map<Row, std::vector<Row>, RowHash> hash_table_; // join key maps to list of right child rows
  Batch left_batch_; // current left child batch
  std::vector<ColumnVector> left_join_columns_; // join keys for current left batch
  std::size_t left_index_; // row index into current left batch
  std::size_t right_index_; // next match from right child to emit for current left row
};

}  // namespace minirel
