#!/usr/bin/env python3
"""Generates the modified TPC-H data set in this directory.

You do not need to run this script: its output is already in this directory.
It is here to document how the data was made, and to regenerate it (for
example, at a different scale factor).

    pip install duckdb
    python3 tpch-data/generate.py [--scale 0.1]

It writes two copies of the same data:

    nation.tbl, customer.tbl, orders.tbl, lineitem.tbl
        One text file per table for our engine, with one row per line and the
        values of a row separated by '|'. The columns are listed in
        schema.sql.
    tpch.duckdb
        A DuckDB database file with the same four tables, for checking query
        results with DuckDB.

The data comes from DuckDB's TPC-H generator and is modified as described at
the top of schema.sql. The names and addresses, which TPC-H fills with
placeholders and random characters, are made up here from the lists of names
below. The script always produces the same data for the same scale factor.
"""

import argparse
import itertools
import random
import string
from pathlib import Path

import duckdb

HERE = Path(__file__).resolve().parent

# For every table: its columns and how each is computed from the tables in
# SOURCES. Keep this in sync with schema.sql.
TABLES = {
    "nation": [
        ("n_nationkey", "BIGINT", "n_nationkey"),
        ("n_name", "VARCHAR", "n_name"),
    ],
    "customer": [
        ("c_custkey", "BIGINT", "c_custkey"),
        ("c_name", "VARCHAR", "person_name"),
        ("c_address", "VARCHAR", "person_address"),
        ("c_nationkey", "BIGINT", "c_nationkey"),
        ("c_phone", "VARCHAR", "c_phone"),
        ("c_acctbal", "DOUBLE", "c_acctbal"),
        ("c_mktsegment", "VARCHAR", "c_mktsegment"),
    ],
    "orders": [
        ("o_orderkey", "BIGINT", "o_orderkey"),
        ("o_custkey", "BIGINT", "o_custkey"),
        ("o_orderstatus", "VARCHAR", "o_orderstatus"),
        ("o_totalprice", "DOUBLE", "o_totalprice"),
        ("o_orderdate", "VARCHAR", "strftime(o_orderdate, '%Y-%m-%d')"),
        ("o_orderpriority", "VARCHAR", "o_orderpriority"),
        ("o_clerk", "VARCHAR", "clerk_name"),
        ("o_shippriority", "BIGINT", "o_shippriority"),
    ],
    "lineitem": [
        ("l_orderkey", "BIGINT", "l_orderkey"),
        ("l_linenumber", "BIGINT", "l_linenumber"),
        ("l_quantity", "DOUBLE", "l_quantity"),
        ("l_extendedprice", "DOUBLE", "l_extendedprice"),
        ("l_discount", "DOUBLE", "l_discount"),
        ("l_tax", "DOUBLE", "l_tax"),
        ("l_returnflag", "VARCHAR", "l_returnflag"),
        ("l_linestatus", "VARCHAR", "l_linestatus"),
        ("l_shipdate", "VARCHAR", "strftime(l_shipdate, '%Y-%m-%d')"),
        ("l_commitdate", "VARCHAR", "strftime(l_commitdate, '%Y-%m-%d')"),
        ("l_receiptdate", "VARCHAR", "strftime(l_receiptdate, '%Y-%m-%d')"),
        ("l_shipinstruct", "VARCHAR", "l_shipinstruct"),
        ("l_shipmode", "VARCHAR", "l_shipmode"),
    ],
}

# The FROM clause that the columns of each table are computed from. The
# customer_people and clerk_people tables hold the names made up below.
SOURCES = {
    "nation": "nation",
    "customer": "customer JOIN customer_people USING (c_custkey)",
    "orders": "orders JOIN clerk_people USING (o_clerk)",
    "lineitem": "lineitem",
}

# Rows are written in the order of these columns, so that the files are the
# same every time the script runs.
ORDER_BY = {
    "nation": "n_nationkey",
    "customer": "c_custkey",
    "orders": "o_orderkey",
    "lineitem": "l_orderkey, l_linenumber",
}

# The lengths of the VARCHAR columns that are made up below, as declared in
# schema.sql.
NAME_LENGTH = 25  # c_name and o_clerk
ADDRESS_LENGTH = 40  # c_address

# For every nation of TPC-H: given names, family names and cities that are
# common there. Names are separated by spaces and cities by commas. Only
# plain letters and '-' are used, so that every name is easy to type in a
# query.
PEOPLE = {
    "ALGERIA": (
        "Amine Karim Yacine Sofiane Nabil Rachid Samir Mourad Farid Hakim Djamel Reda "
        "Walid Bilal Anis Lotfi Amina Yasmine Nadia Samira Lynda Meriem Fatiha Souad "
        "Karima Imane Sabrina Houria Nawal Djamila",
        "Benali Bouzid Belkacem Hamdi Meziane Boudiaf Zerrouki Cherif Mansouri Saadi "
        "Brahimi Toumi Haddad Khelifi Belhadj Amrani Bensalem Ferhat Guerfi Larbi "
        "Mokrani Rahmani Slimani Taleb Ziani Kaci Hamidi Djebbar",
        "Algiers,Oran,Constantine,Annaba,Blida"),
    "ARGENTINA": (
        "Santiago Mateo Joaquin Tomas Nicolas Agustin Facundo Lautaro Ignacio Franco "
        "Gonzalo Martin Ezequiel Maximiliano Federico Leandro Valentina Camila "
        "Florencia Agustina Micaela Rocio Milagros Julieta Antonella Brenda Luciana "
        "Carolina Daniela Soledad",
        "Gonzalez Rodriguez Fernandez Lopez Martinez Garcia Perez Sanchez Romero Sosa "
        "Alvarez Torres Ruiz Ramirez Flores Acosta Benitez Medina Herrera Aguirre "
        "Pereyra Gimenez Molina Castro Ortiz Luna Cabrera Rios",
        "Buenos Aires,Cordoba,Rosario,Mendoza,La Plata"),
    "BRAZIL": (
        "Joao Pedro Lucas Gabriel Rafael Gustavo Felipe Bruno Thiago Rodrigo Leonardo "
        "Marcelo Eduardo Vinicius Caio Diego Ana Beatriz Juliana Fernanda Larissa "
        "Mariana Leticia Amanda Bruna Isabela Patricia Aline Renata Vanessa",
        "Silva Santos Oliveira Souza Lima Pereira Ferreira Costa Rodrigues Almeida "
        "Nascimento Carvalho Araujo Ribeiro Gomes Martins Barbosa Rocha Dias Teixeira "
        "Moreira Cardoso Correia Cavalcanti Barros Freitas Batista Vieira",
        "Sao Paulo,Rio de Janeiro,Salvador,Brasilia,Curitiba"),
    "CANADA": (
        "Liam Noah Ethan Owen Connor Logan Wyatt Carter Nathan Gavin Tyler Brandon "
        "Mitchell Trevor Graham Pierre Emma Olivia Chloe Avery Hannah Madison Brooke "
        "Paige Mackenzie Sydney Genevieve Danielle Heather Leah",
        "Tremblay Roy Gagnon Bouchard Gauthier Morin Lavoie Fortin Cote Belanger "
        "Pelletier Leblanc MacDonald Campbell Fraser Sinclair Reid Stewart Murray "
        "Cameron Ross Bergeron Friesen Chan Singh Kowalski Lefebvre Poirier",
        "Toronto,Montreal,Vancouver,Calgary,Ottawa"),
    "EGYPT": (
        "Mohamed Ahmed Mahmoud Mostafa Omar Youssef Khaled Tarek Hossam Amr Sherif "
        "Hany Wael Ayman Ashraf Ramy Fatma Mona Heba Dina Noha Rania Sara Nourhan "
        "Yasmin Salma Aya Marwa Ghada Hala",
        "Hassan Ibrahim Abdelrahman Elsayed Mansour Farouk Soliman Gaber Shaheen Ragab "
        "Zaki Nasser Fahmy Sabry Kamel Helmy Tantawy Elmasry Darwish Fouad Hegazy "
        "Moussa Ramadan Salem Shalaby Younes Badawy Attia",
        "Cairo,Alexandria,Giza,Luxor,Aswan"),
    "ETHIOPIA": (
        "Abebe Tesfaye Dawit Yohannes Girma Haile Solomon Bekele Getachew Mulugeta "
        "Tadesse Kebede Daniel Samuel Henok Biruk Tigist Hiwot Meseret Selam Bethlehem "
        "Almaz Genet Aster Marta Rahel Saba Liya Mekdes Eden",
        "Alemu Tessema Wolde Negash Desta Asfaw Mengistu Gebre Lemma Worku Demissie "
        "Tefera Ayele Berhane Assefa Fikre Zewde Mekonnen Abera Shiferaw Teshome "
        "Tilahun Kassa Amare Belay Getahun Hailu Yimer",
        "Addis Ababa,Dire Dawa,Mekelle,Gondar,Hawassa"),
    "FRANCE": (
        "Louis Jules Hugo Arthur Antoine Julien Mathieu Olivier Laurent Thierry "
        "Guillaume Maxime Romain Baptiste Clement Etienne Camille Manon Lea Elodie "
        "Marie Sophie Juliette Margaux Pauline Amelie Celine Aurelie Charlotte Lucie",
        "Martin Bernard Dubois Durand Moreau Lambert Simon Michel Leroy Roux Fournier "
        "Bertrand Morel Girard Bonnet Dupont Fontaine Rousseau Mercier Blanc Guerin "
        "Boyer Garnier Chevalier Faure Legrand Gautier Perrin",
        "Paris,Lyon,Marseille,Toulouse,Bordeaux"),
    "GERMANY": (
        "Lukas Jonas Felix Maximilian Paul Leon Tobias Stefan Andreas Matthias Florian "
        "Sebastian Christian Markus Jan Niklas Anna Lena Laura Julia Katharina Johanna "
        "Franziska Sabine Petra Monika Heike Claudia Stefanie Nicole",
        "Mueller Schmidt Schneider Fischer Weber Meyer Wagner Becker Schulz Hoffmann "
        "Schaefer Koch Bauer Richter Klein Wolf Schroeder Neumann Schwarz Zimmermann "
        "Braun Krueger Hofmann Hartmann Lange Werner Krause Lehmann",
        "Berlin,Hamburg,Munich,Cologne,Frankfurt"),
    "INDIA": (
        "Aarav Arjun Rohan Vikram Rahul Amit Sanjay Rajesh Suresh Anil Karthik Manoj "
        "Deepak Nikhil Varun Ashok Priya Ananya Divya Neha Pooja Kavita Sunita Meera "
        "Lakshmi Anjali Shreya Aishwarya Swati Radha",
        "Sharma Patel Singh Kumar Gupta Reddy Iyer Nair Mehta Joshi Desai Rao Verma "
        "Chopra Malhotra Banerjee Chatterjee Mukherjee Pillai Menon Agarwal Kapoor "
        "Bhatt Shah Naidu Mishra Pandey Saxena",
        "Mumbai,Delhi,Bengaluru,Chennai,Kolkata"),
    "INDONESIA": (
        "Budi Agus Bambang Joko Eko Hendra Rudi Dedi Andi Wahyu Rizky Fajar Yusuf Arif "
        "Iwan Teguh Siti Sri Dewi Ratna Wulan Indah Fitri Rina Yuni Lestari Ayu Putri "
        "Nurul Maya",
        "Santoso Wijaya Susanto Hidayat Setiawan Kurniawan Gunawan Saputra Pratama "
        "Nugroho Wibowo Siregar Nasution Lubis Hutapea Simanjuntak Tanuwijaya Halim "
        "Suryadi Purnomo Rahman Firmansyah Utomo Hartono Prasetyo Sutanto Harahap "
        "Permana",
        "Jakarta,Surabaya,Bandung,Medan,Semarang"),
    "IRAN": (
        "Ali Reza Mehdi Hossein Amir Saeed Hamid Majid Behrouz Farhad Kourosh Dariush "
        "Babak Arash Navid Kaveh Zahra Fatemeh Maryam Leila Shirin Nasrin Parisa Neda "
        "Sahar Mina Azadeh Roya Niloufar Golnaz",
        "Ahmadi Hosseini Rezaei Mohammadi Karimi Moradi Jafari Sadeghi Rahimi Kazemi "
        "Ebrahimi Hashemi Mousavi Akbari Ghasemi Najafi Heidari Soltani Farahani "
        "Tehrani Shirazi Yazdani Rostami Bagheri Zamani Salehi Amini Kiani",
        "Tehran,Mashhad,Isfahan,Shiraz,Tabriz"),
    "IRAQ": (
        "Hussein Haider Mustafa Abbas Qasim Jasim Kadhim Saad Firas Laith Mazin Raad "
        "Thamer Zaid Ammar Basim Zainab Noor Hanan Iman Suha Rasha Shaima Duaa Israa "
        "Maysa Ban Lubna Rusul Tamara",
        "Al-Jubouri Al-Tamimi Al-Obeidi Al-Dulaimi Al-Saadi Al-Zubaidi Al-Rubaie "
        "Al-Khafaji Al-Bayati Al-Janabi Al-Hashimi Al-Maliki Al-Shammari Al-Azzawi "
        "Al-Tikriti Al-Samarrai Al-Mosawi Al-Hilli Al-Najjar Al-Basri Al-Kubaisi "
        "Al-Ani Al-Rawi Al-Lami Al-Daraji Al-Sudani Al-Yasiri Al-Amiri",
        "Baghdad,Basra,Mosul,Erbil,Najaf"),
    "JAPAN": (
        "Hiroshi Takashi Kenji Yuki Daisuke Takumi Shota Ryo Kazuki Haruto Sota Naoki "
        "Satoshi Makoto Kenta Tatsuya Yuko Keiko Akiko Sakura Yui Aoi Haruka Misaki "
        "Nanami Ayaka Mai Emi Kaori Tomoko",
        "Sato Suzuki Takahashi Tanaka Watanabe Ito Yamamoto Nakamura Kobayashi Kato "
        "Yoshida Yamada Sasaki Yamaguchi Matsumoto Inoue Kimura Hayashi Shimizu "
        "Yamazaki Mori Abe Ikeda Hashimoto Ishikawa Ogawa Fujita Okada",
        "Tokyo,Osaka,Yokohama,Nagoya,Sapporo"),
    "JORDAN": (
        "Faisal Hamza Rami Fadi Samer Bassam Nidal Issa Jamal Mazen Odai Qusai Anas "
        "Muath Yazan Suleiman Rana Lina Dana Reem Hala Farah Tala Jumana Ruba Abeer "
        "Suzan Hadeel Razan Layan",
        "Al-Masri Khoury Abu-Zaid Al-Khatib Obeidat Al-Majali Tarawneh Bataineh "
        "Al-Zoubi Momani Shboul Al-Rousan Khasawneh Malkawi Al-Fayez Nimri Qaqish "
        "Halaseh Zureikat Dabbas Al-Hadid Rawashdeh Jaradat Smadi Al-Omari Hijazi "
        "Gharaibeh Khalaileh",
        "Amman,Zarqa,Irbid,Aqaba,Madaba"),
    "KENYA": (
        "Brian Kevin Dennis Collins Victor Kiprop Otieno Kamau Mwangi Baraka Juma "
        "Evans Geoffrey Elijah Moses Caleb Faith Mercy Grace Joy Esther Wanjiru Akinyi "
        "Njeri Achieng Wambui Cynthia Purity Naomi Lilian",
        "Kariuki Ochieng Mutua Kiplagat Njoroge Odhiambo Wafula Cheruiyot Maina Omondi "
        "Kimani Korir Nyaga Owino Chege Rotich Mbugua Onyango Karanja Kibet Wekesa "
        "Ndungu Mwakio Langat Gitau Barasa Musyoka Ouma",
        "Nairobi,Mombasa,Kisumu,Nakuru,Eldoret"),
    "MOROCCO": (
        "Hicham Adil Aziz Driss Khalid Mustapha Noureddine Abdellah Brahim Jamal "
        "Younes Zakaria Othmane Anouar Ismail Tariq Fatima Khadija Aicha Zineb Hajar "
        "Salma Ghita Loubna Siham Naima Latifa Hanane Kenza Asmae",
        "Alaoui Bennani Tazi Idrissi El-Fassi Berrada Chraibi Benjelloun Lahlou Bennis "
        "Kettani Sqalli Ouazzani Benkirane El-Idrissi Naciri Filali Zniber Bouzidi "
        "Cherkaoui Daoudi El-Khattabi Guessous Hajji Jettou Lamrani Mernissi Sebti",
        "Casablanca,Rabat,Fes,Marrakesh,Tangier"),
    "MOZAMBIQUE": (
        "Armando Joaquim Alberto Carlos Manuel Antonio Fernando Domingos Paulo Jose "
        "Ernesto Celso Helder Nelson Edson Dercio Graca Luisa Rosa Celeste Isabel "
        "Amelia Teresa Ilda Lurdes Anabela Ivone Zaida Esperanca Felismina",
        "Machel Chissano Mondlane Guebuza Nhaca Macamo Sitoe Cossa Langa Mabunda "
        "Matsinhe Nhantumbo Chilundo Tembe Zandamela Muianga Mucavele Massinga "
        "Manhique Bila Cumbe Mahumane Nhamitambo Zimba Chongo Uamusse Dimande Mabote",
        "Maputo,Matola,Beira,Nampula,Quelimane"),
    "PERU": (
        "Luis Juan Miguel Jorge Cesar Renzo Alonso Piero Oscar Raul Hector Ruben Percy "
        "Wilmer Edwin Julio Maria Lucia Carmen Ximena Fiorella Andrea Paola Gabriela "
        "Pilar Karina Yolanda Mariela Roxana Zoila",
        "Quispe Mamani Huaman Vargas Chavez Mendoza Rojas Diaz Vasquez Espinoza "
        "Gutierrez Castillo Salazar Condori Ramos Cruz Paredes Zevallos Yupanqui Ccori "
        "Huanca Tello Villanueva Palomino Cardenas Navarro Poma Ayala",
        "Lima,Arequipa,Trujillo,Cusco,Chiclayo"),
    "CHINA": (
        "Wei Jun Lei Tao Ming Hao Jian Bo Qiang Peng Yong Feng Chao Bin Kai Long Fang "
        "Na Jing Xiu Yan Mei Hui Xia Lan Ying Juan Min Ting Qing",
        "Wang Li Zhang Liu Chen Yang Huang Zhao Wu Zhou Xu Sun Ma Zhu Hu Guo He Lin "
        "Gao Luo Zheng Liang Xie Tang Deng Cao Shen Song",
        "Beijing,Shanghai,Guangzhou,Shenzhen,Chengdu"),
    "ROMANIA": (
        "Andrei Alexandru Mihai Ionut Cristian Florin Bogdan Razvan Catalin Gheorghe "
        "Vasile Nicolae Marius Daniel Adrian Sorin Elena Ioana Andreea Mihaela "
        "Cristina Alina Raluca Simona Oana Loredana Corina Monica Diana Bianca",
        "Popescu Ionescu Popa Stan Dumitru Stoica Gheorghiu Constantin Marin Tudor "
        "Dobre Barbu Nistor Florea Ene Dinu Georgescu Stanciu Munteanu Matei Lazar "
        "Moldovan Ungureanu Rusu Sandu Vasilescu Preda Manole",
        "Bucharest,Cluj-Napoca,Timisoara,Iasi,Constanta"),
    "SAUDI ARABIA": (
        "Abdullah Fahad Sultan Turki Saud Nasser Bandar Mishal Nawaf Majed Saleh "
        "Abdulaziz Mansour Talal Yasser Ziyad Noura Sarah Maha Haifa Lama Reema Abeer "
        "Amal Hessa Jawaher Munira Latifa Wafa Ghadah",
        "Al-Otaibi Al-Qahtani Al-Ghamdi Al-Harbi Al-Zahrani Al-Dosari Al-Shehri "
        "Al-Mutairi Al-Malki Al-Anazi Al-Subaie Al-Rashid Al-Juhani Al-Amri Al-Balawi "
        "Al-Khaldi Al-Yami Al-Hazmi Al-Sulami Al-Tuwaijri Al-Fadl Al-Rajhi Al-Shahrani "
        "Al-Asiri Al-Baqami Al-Thaqafi Al-Jaber Al-Mansouri",
        "Riyadh,Jeddah,Mecca,Medina,Dammam"),
    "VIETNAM": (
        "Minh Anh Tuan Hung Dung Hai Nam Long Quang Thanh Duc Hieu Khoa Phuc Tien Binh "
        "Lan Huong Thu Mai Linh Trang Ngoc Thao Hoa Yen Nhung Hanh Phuong Diep",
        "Nguyen Tran Le Pham Hoang Huynh Phan Vu Vo Dang Bui Do Ho Ngo Duong Ly Dinh "
        "Truong Doan Lam Trinh Luong Cao Ta Chau Quach Thai Vuong",
        "Hanoi,Ho Chi Minh City,Da Nang,Hai Phong,Can Tho"),
    "RUSSIA": (
        # The women's names all end in 'a' and the men's names do not; see
        # full_name().
        "Ivan Dmitri Sergei Alexei Mikhail Andrei Vladimir Nikolai Pavel Yuri Oleg "
        "Viktor Maxim Roman Boris Anton Olga Anna Elena Natalia Irina Svetlana Tatiana "
        "Ekaterina Daria Polina Ksenia Yulia Marina Galina",
        "Ivanov Smirnov Kuznetsov Popov Vasiliev Petrov Sokolov Mikhailov Novikov "
        "Fedorov Morozov Volkov Alekseev Lebedev Semenov Egorov Pavlov Kozlov Stepanov "
        "Nikolaev Orlov Andreev Makarov Nikitin Zakharov Zaitsev Soloviev Borisov",
        "Moscow,Saint Petersburg,Novosibirsk,Kazan,Yekaterinburg"),
    "UNITED KINGDOM": (
        "Oliver Harry George Jack Charlie Thomas James William Alfie Callum Rhys Ewan "
        "Nigel Simon Declan Stuart Isla Poppy Jessica Lily Sophie Evie Freya Imogen "
        "Niamh Fiona Gemma Harriet Eleanor Zara",
        "Smith Jones Taylor Brown Williams Wilson Davies Roberts Walker Wright "
        "Robinson Thompson Hughes Edwards Green Hall Wood Harris Clarke Turner Hill "
        "Cooper Ward Morris Baker Khan Bennett Shaw",
        "London,Manchester,Birmingham,Glasgow,Leeds"),
    "UNITED STATES": (
        "Michael Christopher Matthew Joshua Andrew Ryan Justin Jacob Anthony David "
        "Robert Marcus Jason Eric Derek Aaron Jennifer Ashley Emily Megan Elizabeth "
        "Samantha Lauren Rachel Stephanie Kayla Michelle Kimberly Amber Brittany",
        "Johnson Miller Davis Anderson Moore Lewis Lee Allen Young King Scott Nelson "
        "Carter Mitchell Phillips Parker Collins Morgan Rivera Hernandez Kim "
        "Washington Brooks Foster Howard Hayes Bryant Coleman",
        "New York,Chicago,Houston,Seattle,Madison"),
}

STREETS = ("Oak Maple Cedar Pine Elm Birch Walnut Willow Chestnut Juniper Magnolia "
           "Hillcrest Lakeview Riverside Sunset Highland Meadow Orchard Garden Market "
           "Church Mill Park Bridge Station Harbor Spring Forest Valley Summit").split()
STREET_TYPES = "St Ave Rd Blvd Ln Dr Way Ct".split()


def full_name(nation, given, family, initial=None):
    # Russian family names have a different form for women.
    if nation == "RUSSIA" and given.endswith("a"):
        family += "a"
    middle = f" {initial}." if initial else ""
    return f"{given}{middle} {family}"


class People:
    """Hands out the names of made-up people. No name is handed out twice."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.used = set()
        self.streams = {nation: self._names(nation) for nation in PEOPLE}

    def _names(self, nation):
        given, family, _ = PEOPLE[nation]
        pairs = list(itertools.product(given.split(), family.split()))
        self.rng.shuffle(pairs)
        # Every combination of a given name and a family name; then, if a
        # large scale factor needs more names than that, the same again with
        # a middle initial.
        for initial in [None] + list(string.ascii_uppercase):
            for given_name, family_name in pairs:
                yield full_name(nation, given_name, family_name, initial)
        raise SystemExit(f"ran out of names for {nation}: add names to PEOPLE")

    def name(self, nation):
        for name in self.streams[nation]:
            if name not in self.used:
                self.used.add(name)
                if len(name) > NAME_LENGTH:
                    raise SystemExit(f"'{name}' is longer than {NAME_LENGTH} characters")
                return name

    def address(self, nation):
        city = self.rng.choice(PEOPLE[nation][2].split(","))
        address = (f"{self.rng.randint(1, 9999)} {self.rng.choice(STREETS)} "
                   f"{self.rng.choice(STREET_TYPES)}, {city}")
        if len(address) > ADDRESS_LENGTH:
            raise SystemExit(f"'{address}' is longer than {ADDRESS_LENGTH} characters")
        return address

    def nation(self):
        return self.rng.choice(list(PEOPLE))


def create_people(con):
    """Creates the customer_people and clerk_people tables, which give every
    customer and every clerk of the TPC-H tables a name."""
    people = People(seed=564)

    # A customer gets a name that is common in their nation, and an address
    # in one of its cities.
    customers = con.execute("SELECT c_custkey, n_name FROM customer "
                            "JOIN nation ON c_nationkey = n_nationkey "
                            "ORDER BY c_custkey").fetchall()
    con.execute("CREATE TEMP TABLE customer_people AS SELECT unnest(?) AS c_custkey, "
                "unnest(?) AS person_name, unnest(?) AS person_address",
                [[key for key, _ in customers],
                 [people.name(nation) for _, nation in customers],
                 [people.address(nation) for _, nation in customers]])

    # The clerks, who each handle many orders, can be from anywhere.
    clerks = [clerk for clerk, in con.execute(
        "SELECT DISTINCT o_clerk FROM orders ORDER BY o_clerk").fetchall()]
    con.execute("CREATE TEMP TABLE clerk_people AS SELECT unnest(?) AS o_clerk, "
                "unnest(?) AS clerk_name",
                [clerks, [people.name(people.nation()) for _ in clerks]])


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--scale", type=float, default=0.1, help="TPC-H scale factor")
    args = parser.parse_args()

    database = HERE / "tpch.duckdb"
    database.unlink(missing_ok=True)

    con = duckdb.connect()  # the original TPC-H tables are generated in memory
    con.execute("INSTALL tpch")
    con.execute("LOAD tpch")
    con.execute(f"CALL dbgen(sf={args.scale})")
    create_people(con)

    # An old storage version, so that older versions of DuckDB (such as the
    # one in the DuckDB web shell) can open the file.
    con.execute(f"ATTACH '{database}' AS out (STORAGE_VERSION 'v1.0.0')")
    for table, columns in TABLES.items():
        select = ", ".join(f"CAST({expr} AS {type_}) AS {name}"
                           for name, type_, expr in columns)
        con.execute(f"CREATE TABLE out.{table} AS SELECT {select} FROM {SOURCES[table]} "
                    f"ORDER BY {ORDER_BY[table]}")

        # Our engine's text format has no way to quote a value.
        for name, type_, _ in columns:
            if type_ == "VARCHAR":
                bad = con.execute(f"SELECT COUNT(*) FROM out.{table} WHERE "
                                  f"contains({name}, '|') OR contains({name}, chr(10))"
                                  ).fetchone()[0]
                if bad:
                    raise SystemExit(f"{table}.{name} has values that contain '|'")

        con.execute(f"COPY (SELECT * FROM out.{table} ORDER BY {ORDER_BY[table]}) "
                    f"TO '{HERE / (table + '.tbl')}' "
                    f"(FORMAT CSV, DELIMITER '|', HEADER FALSE, QUOTE '')")
        rows = con.execute(f"SELECT COUNT(*) FROM out.{table}").fetchone()[0]
        print(f"{table}: {rows} rows")
    con.execute("DETACH out")


if __name__ == "__main__":
    main()
