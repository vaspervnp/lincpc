-- the same answers in boxes, as at the terminal
create database lib;
use lib;
create table books (id int primary key auto_increment, title varchar(30) not null, year int, pages int);
insert into books (title, year, pages) values ('The Odyssey', -700, 541), ('Zorba the Greek', 1946, 320),
    ('Z', 1966, NULL), ('Axion Esti', 1959, 96);
select * from books;
select title, pages from books where pages > 100 order by pages;
select count(*), sum(pages) from books;
select * from books where year > 2000;
update books set pages = 204 where title = 'z';
update books set pages = 204 where title = 'z';
delete from books where year < 0;
select id, title, year from books order by year desc;
describe books;
select * from nothere;
