-- A small example database. Load it into the shell with:
--   ./shell -f ../data/university.sql

CREATE TABLE students (id INTEGER, name VARCHAR(20), major VARCHAR(20), gpa DOUBLE);
INSERT INTO students VALUES (1, 'Ada', 'CS', 3.9);
INSERT INTO students VALUES (2, 'Grace', 'CS', 3.7);
INSERT INTO students VALUES (3, 'Alan', 'Math', 3.5);
INSERT INTO students VALUES (4, 'Edsger', 'Math', 3.2);
INSERT INTO students VALUES (5, 'Barbara', 'Physics', 3.8);
INSERT INTO students VALUES (6, 'Donald', 'CS', 2.9);

CREATE TABLE courses (id INTEGER, title VARCHAR(30), credits INTEGER);
INSERT INTO courses VALUES (564, 'Database Systems', 4);
INSERT INTO courses VALUES (537, 'Operating Systems', 4);
INSERT INTO courses VALUES (240, 'Discrete Mathematics', 3);

CREATE TABLE enrolled (student_id INTEGER, course_id INTEGER, grade DOUBLE);
INSERT INTO enrolled VALUES (1, 564, 4.0);
INSERT INTO enrolled VALUES (1, 537, 3.5);
INSERT INTO enrolled VALUES (2, 564, 3.5);
INSERT INTO enrolled VALUES (3, 240, 4.0);
INSERT INTO enrolled VALUES (3, 564, 3.0);
INSERT INTO enrolled VALUES (4, 240, 2.5);
INSERT INTO enrolled VALUES (5, 537, 4.0);
INSERT INTO enrolled VALUES (6, 564, 2.0);
INSERT INTO enrolled VALUES (6, 240, 3.0);
