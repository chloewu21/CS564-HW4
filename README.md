# Assignment 4: Query Operators

This write-up is in Markdown. Most code editors (e.g., VSCode, CLion) will natively support Markdown previewing. To view it in VSCode, press Cmd + Shift + P on Mac or Ctrl + Shift + P on Windows and type “Markdown: Open as Preview” into the search bar. It should then open a window that lets you view the write-up in a more readable format.

In the last assignment, you built a buffer manager, the part of a database system that decides which pages of the database are kept in memory. In this assignment, you will build a mini OLAP engine that supports several query operators: selection, projection, joins, and aggregation.

You are allowed to use AI tools (e.g., ChatGPT, Claude, Gemini) for this assignment. Additionally, you must submit a short AI use disclosure statement to Canvas that states whether you used AI, and if so, in what ways.

## Conceptual Overview

In this assignment, you will implement four query operators for a bare-bones analytical (OLAP) database engine: sequential scan, projection, hash join, and aggregation. All the other infrastructure needed for your engine to function properly is provided. This includes a parser library, binder, optimizer, and columnar storage layer. You will also port your buffer manager from the previous assignment, as it will be used in the storage layer.

### Executor Model

Your engine will use the vectorized query execution model. The vectorized query execution model is similar to the volcano (iterator) model that you’ve seen in lecture, but it passes batches of rows instead of individual tuples. This is because calling a function for every row of a large table is slow, and passing batches of rows reduces overhead and improves CPU cache locality. It also enables certain optimizations, such as using SIMD hardware instructions (although we will not do this in the assignment).

The engine executes a query as a tree of operators that is similar to the query’s relational algebra tree. For example, let’s take a database schema with a table `Students(name,class_year,student_id)` and the query `SELECT name FROM Students WHERE class_year > 2`. Below is a picture of the query plan for this query. As we can see, this query has two operators. These are a scan (includes filter) operator for the `Students` table, and a projection that projects the name column from the `Students` table. Additionally, note that the sequential scan feeds into the projection operator. When one operator feeds its output into another, we call the first operator the child and the second operator the parent. In this query, the sequential scan is the projection's child, and the projection is the sequential scan's parent. An operator can have more than one child (e.g., a join has two), and the operator at the top of the tree, which has no parent, returns the result of the query.

![Query plan of `SELECT name FROM Students WHERE class_year > 2`](assets/query_tree.png)

Below is an example of a query with a join. Suppose we add a second table, `Roster(class_id,class_name,student_id)`, and take the query `SELECT name FROM Students JOIN Roster ON Students.student_id = Roster.student_id WHERE class_name = 'Database Systems'`, which returns the names of the students in the `Database Systems` class. This query has four operators: two sequential scans, a hash join, and a projection. Each table has one sequential scan, and the  scan on the `Roster` table includes a filter that keeps rows of students in the `Database Systems` class. Both sequential scans feed into the hash join, which combines rows from the two tables with the same student_id. The hash join then feeds into the projection, which projects the name column. Since the hash join has two children, we call the sequential scan of the `Students` table its left child, and the sequential scan of the `Roster` table its right child.

![Query plan of `SELECT name FROM Students JOIN Roster ON Students.student_id = Roster.student_id WHERE class_name = 'Database Systems'`](assets/join_query_tree.png)

In this assignment, you are only responsible for implementing the operators themselves. You will not be responsible for creating the tree of operators. The provided code parses the query, decides which operators it needs, and connects each operator to its children.

### Batches and Column-Oriented Storage

The engine uses columnar storage, both in memory and on disk. A batch does not store its rows one after the other. It stores one array per column, holding the value of that column for every row in the batch. For example, given the same database schema as above (`Students(name,class_year,student_id)`), a batch of size three representing this table would be stored as three arrays, one for each column.

We can utilize this layout to write faster code for our operators. For example, take the query `SELECT name FROM Students WHERE class_year > 2`. For this query, we can find students above year 2 by iterating through the array of `class_year` values in a batch, without touching the other two columns.  This is faster than stepping through the batch row by row, since the loop only looks at the values it needs. Additionally, because they are stored right next to each other in memory, we gain spatial locality when accessing them.

### Expressions

Queries contain expressions, which include both conditions and computations. For example, take the database schema `Students(name,class_year,student_id)` and query `SELECT name, 4 - class_year FROM Students WHERE class_year > 2`. In this query, `class_year > 2` is a condition, and `4 - class_year` is a computation. The engine represents these as expressions. In this assignment, we provide the implementation of expressions. Your operators are only responsible for evaluating the expressions they are given. Like the operators themselves, expressions work on batches instead of individual rows. Evaluating an expression on a batch computes it for every row of the batch at once, and returns one array with a value for each row.

### Supported Operators

In this assignment, you will implement four operators: sequential scan, projection, hash join, and aggregation. The output of each operator is a batch of rows. The sequential scan operator creates batches from a table stored on disk, while the other three operators take batches from their inputs and produce new batches. The header file of each operator contains its full specification, although we provide an overview of each operator’s functionality below:

- **Sequential Scan:** The sequential scan operator reads a table from disk and returns its rows in batches. It can also have a filter, which is represented by an expression. If it has a filter, it returns the rows that satisfy the filter's condition. For example, in the query `SELECT name FROM Students WHERE class_year > 2`, the operator reads the `Students` table and only returns the students who are above year 2. Since the sequential scan operator is the only one that reads data from disk, it is also the only one that interacts with the buffer manager.
- **Projection:** The projection operator selects a specific subset of columns from the input and discards the rest. It can also evaluate an expression on the input's columns and output the result. Like the sequential scan operator, it can also have a filter represented by an expression. If it has a filter, it only returns the rows that satisfy the filter's condition.
- **Hash Join:** The hash join operator combines rows from its two children, which we call the left child and the right child. It outputs one row for every pair of a left row and a right row that have the same join key. The join key is represented by two expressions, one that is evaluated on the rows of the left child and one that is evaluated on the rows of the right child. If it has no join key, it outputs every pair of a left row and a right row (i.e., a cross product).
- **Aggregation:** The aggregation operator computes the aggregate functions (`COUNT`, `SUM`, `MIN`, `MAX`, and `AVG`) of a query over all the rows of its input, and outputs a single row that holds their results. Expressions represent the arguments of the aggregate functions.

### Engine Architecture

To complete the assignment, it may help to understand the parts of the engine that aren’t the executor and how they interact with queries and the execution engine. Again, we provide implementations of all these components. We will run unit tests on your execution operator implementations and end-to-end tests using the whole engine.

The engine includes the following components:
- **Parser:** The parser checks that the query is valid SQL and turns it into an abstract syntax tree (AST). We use the open-source [Hyrise SQL parser](https://github.com/hyrise/sql-parser) as the parser implementation in this assignment. It is already in the repository, and when we build the code, we build the library from source so it is built appropriately for your setup/OS.
- **Binder:** The binder checks that the tables and columns in the AST exist in the database. Then, it turns the AST into a logical plan. The logical plan represents the query as a relational algebra tree.
- **Optimizer:** The optimizer turns the logical plan into a physical plan, which defines the set of operators the execution engine runs and the order in which it runs them.
- **Execution Engine:** The execution engine executes the query by forming data into batches, sending them through operators, and consolidating the results at the end of the query. Your operator implementations are a part of the execution engine.

Overall, this engine lets you run end-to-end SQL queries using the operators you implement!

## Assignment Overview

In this assignment, you will implement four operators: sequential scan, projection, hash join, and aggregation. Additionally, we will have end-to-end tests on your code using SQL queries. The points will be divided as follows:
1. (20 points) Sequential scan operator tests
2. (20 points) Projection operator tests
3. (20 points) Hash join operator tests
4. (20 points) Aggregation operator tests
5. (20 points) End-to-end SQL tests

The assignment is worth 100 points in total. There is also an optional benchmark and report worth up to 10 bonus points (see **Bonus: Benchmarking**).

### Implementation Details

#### Buffer Manager

This assignment uses the buffer manager you implemented in the previous assignment. Before you start, copy your implementation into the following files, replacing the files of the same name:
- [src/include/storage/lru_buffer_manager.h](src/include/storage/lru_buffer_manager.h)
- [src/storage/lru_buffer_manager.cpp](src/storage/lru_buffer_manager.cpp)
- [src/include/storage/clock_buffer_manager.h](src/include/storage/clock_buffer_manager.h)
- [src/storage/clock_buffer_manager.cpp](src/storage/clock_buffer_manager.cpp)

You do not need to make any changes to your code. Additionally, you do not need to submit your buffer manager again. On Gradescope, your executors will be tested with the buffer manager reference solution.

#### Executor Implementation

All four operator classes (`SeqScanExecutor`, `ProjectionExecutor`, `HashJoinExecutor`, and `AggregationExecutor`) are derived from the base Executor class. The Executor class header, [src/include/executor/executor.h](src/include/executor/executor.h), contains the specifications for the two functions (`init` and `next`) you should implement for each of the derived classes. It also contains the general specification of all executors. The header file of each derived class contains the specification of that executor.

The `Executor` class has two members you use for your implementation. The first member, `context_`, contains the buffer manager and the catalog (`buffer_manager` and `catalog` in the `ExecutorContext` struct). You will use the buffer manager in your sequential scan implementation to read in table data. You don't need to use the catalog, as the binder mainly uses it to resolve table and column names. The second, `output_schema_`, contains the schema of the data that the executor returns. Since this is a private variable, you can read it by calling the `output_schema()` function.

Each derived executor class also has members that you use for your implementation. The first member, `plan_`, contains the executor's plan, which includes the information the executor needs to compute its output. For example, the plan of the sequential scan (the `PhysicalSeqScan` class) has members that represent the table being read and the filter being applied (table and predicate). The plan classes of all four executors are in [src/include/planner/physical_plan.h](src/include/planner/physical_plan.h). The other members of each derived executor class are the executor's children, which provide its input batches. The projection and aggregation executors have one child (`child_`), while the hash join executor has two (`left_` and `right_`). The sequential scan executor has no children, since it reads its data from disk. You are allowed to add any private members or helper functions you need to the header and implementation files of your executors.

Your executors will also use the following provided classes. You should not modify them, but you can read their header files to understand them.
- [src/include/common/batch.h](src/include/common/batch.h): The `Batch` class represents a batch of rows. It stores its rows as one `ColumnVector` per column. A batch can hold at most `BATCH_SIZE` (1024) rows.
- [src/include/common/types.h](src/include/common/types.h): The `Value` class represents a single value of any type. A `Row` is a list of `Value`s.
- [src/include/planner/expression.h](src/include/planner/expression.h): The `Expression` class represents an expression. Its `evaluate` function computes the expression for every row of a batch. This file also contains the `AggregateCall` struct, which represents an aggregate function and its argument.
- [src/include/planner/physical_plan.h](src/include/planner/physical_plan.h): The physical plan classes (`PhysicalSeqScan`, `PhysicalProjection`, `PhysicalHashJoin`, `PhysicalAggregation`) contain information that the executor needs to compute its output. Instances of these classes are passed in the constructors of the executors.
- [src/include/catalog/schema.h](src/include/catalog/schema.h): The `Schema` class has the names and types of the columns of a table or of an executor's output.
- [src/include/storage/table.h](src/include/storage/table.h) and [src/include/storage/file.h](src/include/storage/file.h): The `Table` and `File` classes provide the representation of a table stored on disk. The sequential scan uses them to read table pages.
- [src/include/storage/buffer_manager.h](src/include/storage/buffer_manager.h): The `BufferManager` class from the previous assignment.
- [src/include/common/status.h](src/include/common/status.h): The Status class has the status codes used by the engine. The documentation in this class should explain the status codes.

You will submit a zip file with nine source code files to Gradescope:
- [src/include/executor/seq_scan_executor.h](src/include/executor/seq_scan_executor.h) and [src/executor/seq_scan_executor.cpp](src/executor/seq_scan_executor.cpp): Header and implementation files for the `SeqScanExecutor` class
- [src/include/executor/projection_executor.h](src/include/executor/projection_executor.h) and [src/executor/projection_executor.cpp](src/executor/projection_executor.cpp): Header and implementation files for the `ProjectionExecutor` class
- [src/include/executor/hash_join_executor.h](src/include/executor/hash_join_executor.h) and [src/executor/hash_join_executor.cpp](src/executor/hash_join_executor.cpp): Header and implementation files for the `HashJoinExecutor` class
- [src/include/executor/aggregation_executor.h](src/include/executor/aggregation_executor.h) and [src/executor/aggregation_executor.cpp](src/executor/aggregation_executor.cpp): Header and implementation files for the `AggregationExecutor` class
- [benchmark/benchmark.cpp](benchmark/benchmark.cpp): Your benchmarking workloads (only graded if you do the bonus; `make submit` includes it either way)

The `make submit` command (more details in the **Building the Codebase** section) will create this zip file for you.

### Tests

We will determine the 100 points for the executors and the end-to-end SQL queries based on the results of running your implementation on our tests on Gradescope. We provide a test file for each executor ([test/seq_scan_executor_test.cpp](test/seq_scan_executor_test.cpp), [test/projection_executor_test.cpp](test/projection_executor_test.cpp), [test/hash_join_executor_test.cpp](test/hash_join_executor_test.cpp), and [test/aggregation_executor_test.cpp](test/aggregation_executor_test.cpp)) and one for the end-to-end SQL queries ([test/sql_test.cpp](test/sql_test.cpp)) so that you can debug your implementations. Each file contains a small, basic test similar to the ones we use on Gradescope to grade your implementation. You are encouraged to write your own tests to debug your work.

On Gradescope, all tests run with your implementations of the four executors. All four of your executors must compile for the tests to run.

The tests will use classes and functions implemented in [test/include/test_util.h](test/include/test_util.h). The small examples given use the functionality in the test utilities. It may be useful for you to view the documentation in this file.

### Running SQL Queries

We also provide an interactive SQL shell that runs queries using your executors. [data/university.sql](data/university.sql) contains a small example database that you can load into the shell. Below, is an example of running a query in the shell. The `EXPLAIN` command shows the logical plan and the physical plan of a query. The physical plan shows the operators that the engine executes.

```
$ ./shell -f ../data/university.sql
Created table students
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Created table courses
Inserted 1 row
Inserted 1 row
Inserted 1 row
Created table enrolled
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
Inserted 1 row
minirel> SELECT name, gpa FROM students WHERE major = 'CS';
name   | gpa
-------+----
Ada    | 3.9
Grace  | 3.7
Donald | 2.9
(3 rows)
minirel> EXPLAIN SELECT COUNT(*), AVG(gpa) FROM students WHERE major = 'CS';
Logical plan:
Aggregation compute COUNT(*), AVG(students.gpa)
  Selection (students.major = 'CS')
    Scan students

Physical plan:
Aggregation compute COUNT(*), AVG(students.gpa)
  SeqScan students filter (students.major = 'CS')
```
We encourage you to make your own small databases to test your executors by writing SQL files similar to [data/university.sql](data/university.sql) and loading them into the shell with the `-f` flag.

The shell also supports the following commands:
- `\d`: Lists the tables loaded into the database.
- `\stats`: Prints the buffer manager statistics.
- `\q`: Quits the shell. Tables are not saved when the shell exits.

The engine supports a subset of SQL. A column of a table has one of the following types:
- `INTEGER`: An integer (e.g., `42`).
- `DOUBLE`: A floating-point number (e.g., `2.5`).
- `VARCHAR(n)`: A string of at most `n` characters (e.g., `'abc'`), where `n` is at most 255.

A query can use the following operators and functions:
- Arithmetic operators: `+`, `-`, `*`, `/`, and `%`
- Comparison operators: `=`, `<>`, `<`, `<=`, `>`, `>=`, and `BETWEEN`
- Logical operators: `AND`, `OR`, and `NOT`
- Aggregate functions: `COUNT(*)`, `COUNT`, `SUM`, `MIN`, `MAX`, and `AVG`

To create a table, use the `CREATE TABLE` statement. A table can have one or more columns, which can have any of the types above. For example, `CREATE TABLE students (id INTEGER, name VARCHAR(20), gpa DOUBLE)` would be a valid SQL statement in our engine. 

We can insert data into a table in two ways. First, you can use the `INSERT INTO` statement to insert one row into a table. In this statement, the values are given in the order of the table's columns. For example, `INSERT INTO students VALUES (1, 'Ada', 3.9)` inserts a row into the `students` table. Second, the `COPY` statement can be used to load the rows of a text file into a table. For example, `COPY students FROM 'students.tbl'` loads the rows of the file `students.tbl` into the `students` table. The path of the file is relative to the directory that you run the shell in. To create your own text file, write one row per line, with the values of the row in the order of the table's columns and separated by `|`. Strings are written without quotes. For example, a file with two rows for the `students` table above could contain:
```
1|Ada|3.9
2|Grace|3.7
```
The engine also supports selections (`SELECT`), filters (`WHERE`), aggregations, and joins. Anything else (e.g., `GROUP BY`, `ORDER BY`, `LIMIT`, subqueries, `UPDATE`, `DELETE`, `DROP TABLE`) is not supported.

### The TPC-H Dataset

We also provide a small, simplified version of the [TPC-H](https://www.tpc.org/tpch/) dataset in the [tpch-data](tpch-data) directory. The TPC-H dataset and queries are used as the academic standard benchmark for analytical database systems. Our version of the TPC-H dataset contains business-oriented data (products, orders, customers) and has four tables:

| Table | Rows | Description | Columns |
|------|-----|--------------|-------------------------|
| `nation` | 25 | countries | `n_nationkey`, `n_name` |
| `customer` | 15,000 | customers | `c_custkey`, `c_name`, `c_address`, `c_nationkey`, `c_phone`, `c_acctbal`, `c_mktsegment` |
| `orders` | 150,000 | orders placed by customers | `o_orderkey`, `o_custkey`, `o_orderstatus`, `o_totalprice`, `o_orderdate`, `o_orderpriority`, `o_clerk`, `o_shippriority` |
| `lineitem` | 600,572 | products in orders | `l_orderkey`, `l_linenumber`, `l_quantity`, `l_extendedprice`, `l_discount`, `l_tax`, `l_returnflag`, `l_linestatus`, `l_shipdate`, `l_commitdate`, `l_receiptdate`, `l_shipinstruct`, `l_shipmode` |

The tables can be joined with one another on the following columns:
- `customer` and `nation`: `c_nationkey = n_nationkey` matches each customer with their country.
- `orders` and `customer`: `o_custkey = c_custkey` matches each order with the customer who placed it.
- `lineitem` and `orders`: `l_orderkey = o_orderkey` matches each product in an order with its order.

For example, the query `SELECT COUNT(*) FROM orders JOIN customer ON o_custkey = c_custkey JOIN nation ON c_nationkey = n_nationkey WHERE n_name = 'CANADA'` returns the number of orders placed by customers in Canada.

The types of the columns and the schemas of the tables in our version of the TPC-H dataset are in [tpch-data/schema.sql](tpch-data/schema.sql). Some tips to write TPC-H queries include:
- Dates are strings of the form `'YYYY-MM-DD'`. Dates in this form can be compared as strings. For example, `l_shipdate >= '1994-01-01'` is true for the dates on or after January 1, 1994.
- Since our implementation only has a hash join, joins on non-equality conditions (e.g., `a.c_acctbal > b.c_acctbal`) will be implemented as two operators: a hash join without keys and a projection. This means that these joins will be significantly slower. It may be more convenient for your queries to only include equijoins (joins on only equality conditions), as these will be implemented with the hash join executor, which is much faster.

The [tpch-data](tpch-data) directory contains the dataset in two formats:
- `.tbl` files: Text files meant for our engine, in the format read by the `COPY` statement.
- `tpch.duckdb` file: [DuckDB](https://duckdb.org) database file, for checking your results (see the next section).

The `--tpch` flag of the shell creates the four tables and loads them into our engine:
```
$ ./shell --tpch
Copied 25 rows into nation
Copied 15000 rows into customer
Copied 150000 rows into orders
Copied 600572 rows into lineitem
minirel> SELECT COUNT(*), SUM(o_totalprice), MAX(o_totalprice) FROM orders
    ...> WHERE o_orderdate >= '1995-01-01' AND o_orderdate < '1996-01-01';
COUNT(*) | SUM(orders.o_totalprice) | MAX(orders.o_totalprice)
---------+--------------------------+-------------------------
   22909 |         3269894993.32001 |                452805.02
(1 row)
```

In C++ code, the function `load_tpch` in [src/include/database/tpch.h](src/include/database/tpch.h) also loads the TPC-H tables into our engine. [benchmark/benchmark.cpp](benchmark/benchmark.cpp) shows how to use this function and execute a query with our TPC-H dataset in C++ code.

### Using the DuckDB Shell

[DuckDB](https://duckdb.org) is an analytical database system that also runs [inside a web browser](https://duckdb.org/docs/stable/clients/wasm/overview). In this section, we show how you can use it to test the correctness of your executor implementations.

#### Web Client
1. Open [shell.duckdb.org](https://shell.duckdb.org) in your browser.
2. Type `.files add` and press Enter. In the file dialog that opens, choose the file [tpch-data/tpch.duckdb](tpch-data/tpch.duckdb) from this repository.
3. Open the database file and make it the current database with the following SQL code:
   ```sql
   ATTACH 'tpch.duckdb' AS tpch (READ_ONLY);
   USE tpch;
   ```
4. Run any queries of your choice. It should support a superset of the SQL queries we support in the shell.

Here is an example output from using the DuckDB web client to load in our TPC-H dataset:

![Example DuckDB Web Client Output](assets/duckdb_web_client.png)

#### Local Installation
Alternatively, you can also download the DuckDB CLI from the following [link](https://duckdb.org/docs/installation). After this, you should be able to load the dataset with the command `duckdb -readonly tpch-data/tpch.duckdb`.

When comparing your results against DuckDB, consider the following:
- The rows can be in different orders. Without an `ORDER BY` statement, a database system can return the rows of a result in any order. Therefore, you should compare the results as sets instead of ordered lists.
- Floating-point arithmetic may differ between the two engines due to rounding errors.
- To toggle integer division in DuckDB, use the `//` operator. In our engine, integer division will return an integer (e.g., `7/2` is `3`). In DuckDB’s engine, the `/` operator always returns a value of type `DOUBLE`.

### Bonus: Benchmarking

This part is optional and worth up to 10 bonus points. In it, you will write a benchmark for your executors with at least one workload. [benchmark/benchmark.cpp](benchmark/benchmark.cpp) contains an example workload. This workload loads the TPC-H tables (see **The TPC-H Dataset**), runs a query with a filter and an aggregation on the `lineitem` table, and reports the result of the query, its running time, and the buffer manager's statistics. The provided workload may not be your benchmark.

The example code also shows how to measure a query without measuring the time it takes to load the tables, and a method (although others, such as the Unix `time` command, are also fine) for measuring the time your code takes to execute.

Your benchmark should also use the TPC-H dataset. It is large enough to give meaningful measurements, and you can check that a query computes the right answer before you measure it with DuckDB.

To earn the bonus points, you must meet the following requirements:
- Write at least one benchmark in [benchmark/benchmark.cpp](benchmark/benchmark.cpp) that helps you understand the performance of one of your executors. It must vary one factor (e.g., input size (can be done with filtering), buffer pool implementation, etc.) and measure its impact on performance.
- For each run, record the running time. Run each configuration several times (at least 3) and report the average.
- Write a short report and upload it as a PDF to Canvas (not Gradescope). It must contain the following sections:
  1. **Workloads**: for the benchmark, describe what it does and why you chose it.
  2. **Results**: at least one graph (using Matplotlib, Google Sheets, Excel, etc.) that shows the results of the benchmark. Label the axes, include units, and add a legend.
  3. **Discussion**: explain the impact of your chosen factor on performance, and what this implies about the executor's implementation.

Be sure to build in Release mode when collecting benchmark numbers (see **Building the Codebase** section). Debug builds are much slower and will not accurately measure the performance of your implementations.

## Building the Codebase

### Prerequisites

- A C++17 compiler (GCC or Clang)
- CMake 3.20 or newer
- An internet connection, since CMake will download [GoogleTest](https://github.com/google/googletest) automatically

### Windows Setup

To build this assignment on Windows computers, we recommend using [Windows Subsystem for Linux (WSL)](https://learn.microsoft.com/en-us/windows/wsl/about). The Gradescope autograder currently uses Ubuntu 22.04. So, if you install Ubuntu 22.04 with WSL, you will have a development environment identical to the grading environment. Although you can develop on this codebase with pure Windows compiler toolkits (e.g., MinGW-w64), they usually behave differently from Ubuntu and macOS environments and are harder to configure.

This [link](https://learn.microsoft.com/en-us/windows/wsl/install) provides a decent overview of how to install WSL on a Windows machine. Here are some brief instructions on installing WSL on a Windows computer:

1. Check that virtualization is enabled on Windows. First, open Task Manager (Ctrl + Shift + Esc) and click the Performance tab (the second tab from the left) to see if Virtualization is enabled. If it is enabled, then proceed to the next step. If it is not enabled, you may need to enable it in your BIOS (probably by restarting your computer, pressing F1/F2 or another key to enter your BIOS settings, then finding the virtualization setting and enabling it; this varies by computer). You may also need to open Windows Features and enable the Virtual Machine Platform setting and/or the Windows Subsystem for Linux setting. Enabling these settings will require you to restart your computer.
2. Once virtualization is enabled (check via Task Manager), from PowerShell, run `wsl --install -d Ubuntu-22.04`. You may need to run `wsl --install --web-download -d Ubuntu-22.04` instead if the download or install process hangs.
3. If Ubuntu 22.04 is installed successfully, then load up the Ubuntu instance and run:
```bash
sudo apt update
sudo apt install build-essential gdb cmake
```
4. Download and extract the codebase to a directory on your Ubuntu instance. It should be built with the commands in the write-up.
5. VSCode: Install the WSL VSCode extension. Open VSCode, then press `Ctrl + Shift + P`. It should open the Command Palette. Type "WSL: Connect to WSL". It should connect to WSL, and then you can use the File menu to open the assignment codebase.

### Building in Debug Mode (useful for tests)
From the root of the repository:

```bash
mkdir build
cd build
cmake -DCMAKE_BUILD_TYPE=Debug ..
make -j$(nproc)
```

### Building in Release Mode (useful for benchmarking)
From the root of the repository:

```bash
mkdir build
cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
```

### Running Tests and Benchmarks

On a successful build, there should be the following executables in the `build/` directory:
- `seq_scan_executor_test`: contains tests for the sequential scan executor
- `projection_executor_test`: contains tests for the projection executor
- `hash_join_executor_test`: contains tests for the hash join executor
- `aggregation_executor_test`: contains tests for the aggregation executor
- `sql_test`: contains tests that run SQL queries using several executors
- `shell`: the interactive SQL shell
- `benchmark`: contains the benchmarking code

You can run the tests by:
```bash
./seq_scan_executor_test # Runs sequential scan executor tests
./projection_executor_test # Runs projection executor tests
./hash_join_executor_test # Runs hash join executor tests
./aggregation_executor_test # Runs aggregation executor tests
./sql_test # Runs SQL tests
```

You can run the shell by:
```bash
./shell -f ../data/university.sql # Starts the SQL shell with the example database
./shell --tpch # Starts the SQL shell with the TPC-H tables
```

You can run the benchmarks by:
```bash
./benchmark # Runs benchmark
```

### Submitting your Code
As mentioned above, you should submit the following files for grading:
- [src/include/executor/seq_scan_executor.h](src/include/executor/seq_scan_executor.h) and [src/executor/seq_scan_executor.cpp](src/executor/seq_scan_executor.cpp)
- [src/include/executor/projection_executor.h](src/include/executor/projection_executor.h) and [src/executor/projection_executor.cpp](src/executor/projection_executor.cpp)
- [src/include/executor/hash_join_executor.h](src/include/executor/hash_join_executor.h) and [src/executor/hash_join_executor.cpp](src/executor/hash_join_executor.cpp)
- [src/include/executor/aggregation_executor.h](src/include/executor/aggregation_executor.h) and [src/executor/aggregation_executor.cpp](src/executor/aggregation_executor.cpp)
- [benchmark/benchmark.cpp](benchmark/benchmark.cpp): Your benchmarking workloads (only graded if you do the bonus; `make submit` includes it either way)

You can create the submission zip file by:
```bash
cd build # Assumes you have already built the codebase as explained in prior steps
make submit # There should be a submission.zip file in the build directory
```
The file `submission.zip` should be in the `build` directory.

## C++ Resources

This codebase is implemented in modern C++. Here are some resources for learning C++:
- [Learn C++](https://learncpp.com/): Tutorials on many modern C++ concepts.
- [C++ reference](https://cppreference.com/): Unofficial summary and examples on the C++ standard library.
- [15-445 Bootcamp](https://github.com/cmu-db/15445-bootcamp): Tutorials on modern C++ concepts.
