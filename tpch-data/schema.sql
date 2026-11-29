-- The tables of the modified TPC-H database in this directory, in the SQL
-- dialect of our engine. Compared to the original TPC-H schema:
--   * only lineitem, orders, customer and nation are included;
--   * columns that refer to tables that are not included (l_partkey,
--     l_suppkey and n_regionkey) are removed, and so are the free-text
--     comment columns;
--   * DECIMAL columns are DOUBLE, and DATE columns are VARCHAR(10) strings
--     of the form 'YYYY-MM-DD', which sort in date order;
--   * customers and clerks have the names of people (c_name and o_clerk),
--     and customers have a street address in a city of their nation
--     (c_address), instead of placeholders and random characters.

CREATE TABLE nation (
  n_nationkey INTEGER,
  n_name VARCHAR(25)
);

CREATE TABLE customer (
  c_custkey INTEGER,
  c_name VARCHAR(25),
  c_address VARCHAR(40),
  c_nationkey INTEGER,
  c_phone VARCHAR(15),
  c_acctbal DOUBLE,
  c_mktsegment VARCHAR(10)
);

CREATE TABLE orders (
  o_orderkey INTEGER,
  o_custkey INTEGER,
  o_orderstatus VARCHAR(1),
  o_totalprice DOUBLE,
  o_orderdate VARCHAR(10),
  o_orderpriority VARCHAR(15),
  o_clerk VARCHAR(25),
  o_shippriority INTEGER
);

CREATE TABLE lineitem (
  l_orderkey INTEGER,
  l_linenumber INTEGER,
  l_quantity DOUBLE,
  l_extendedprice DOUBLE,
  l_discount DOUBLE,
  l_tax DOUBLE,
  l_returnflag VARCHAR(1),
  l_linestatus VARCHAR(1),
  l_shipdate VARCHAR(10),
  l_commitdate VARCHAR(10),
  l_receiptdate VARCHAR(10),
  l_shipinstruct VARCHAR(25),
  l_shipmode VARCHAR(10)
);
