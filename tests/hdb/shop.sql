-- a first walk through HellenDB: answers as "mysql -B" prints them
show databases;
create database shop;
use shop;
create table items (
    id int primary key auto_increment,
    name varchar(20) not null,
    price int,
    city char(10)
);
create table cities (name varchar(10) primary key, country char(2));
show tables;
describe items;
insert into items (name, price, city) values ('lamp', 1200, 'Athens'), ('desk', 8900, 'Patras'), ('pen', 150, NULL);
insert into items values (10, 'chair', 4500, 'Athens');
insert into items (name, price) values ('rug', 3000);
insert into cities values ('Athens', 'GR'), ('Patras', 'GR'), ('Nicosia', 'CY');
select * from items;
select name, price * 2 as twice from items where price > 1000 order by price desc;
select count(*), sum(price), min(price), max(name) from items;
select city, count(*) as n, sum(price) from items group by city;
select i.name, c.country from items i join cities c on i.city = c.name order by i.name;
update items set price = price + 10 where city = 'athens';
delete from items where name like 'p%';
select id, name, price from items order by name;
select name from items where id in (1, 10, 11) and price between 1000 and 5000;
select name from items order by id limit 1, 2;
select last_insert_id(), database(), 7 div 2, 7 mod 2, -7 div 2, length('hello');
select 1 + 1, 'a' = 'A', null is null, 1 and null, 0 and null, 'abc' like 'A_c';
-- what is refused, and why
insert into items values (10, 'dup', 1, 'x');
insert into items (price) values (5);
insert into items (name, price) values ('a name that is far too long', 5);
insert into items (name, price) values ('x', 'cheap');
select * from nothere;
select nothing from items;
select 2000000000 + 2000000000;
selec 1;
select 7 / 2;
drop table cities;
show tables;
drop database shop;
show databases;
