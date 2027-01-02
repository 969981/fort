#pragma once

#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>

#include <conf/confappbackup.h>
#include <conf/confmigration.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

class ConfMigrationTest : public Test
{
protected:
    void createOldDb(const QString &filePath);
    void createDbWithoutScenarios(const QString &filePath);
    void createDbWithDupApps(const QString &filePath);

    static bool openDb(SqliteDb &db);
    static QString blockInetApps(SqliteDb &db);
    static QString scenarios(SqliteDb &db);

    QTemporaryDir m_tempDir;
};

// The DB of the version 80: the "block_inet" column was named "lan_only"
void ConfMigrationTest::createOldDb(const QString &filePath)
{
    QByteArray sql = FileUtil::readFileData(":/conf/migrations/1.sql");
    ASSERT_EQ(sql.count("block_inet "), 1);
    sql.replace("block_inet ", "lan_only ");

    SqliteDb db(filePath);
    ASSERT_TRUE(db.open());
    ASSERT_TRUE(db.execute(sql));
    ASSERT_TRUE(db.execute("INSERT INTO app(path, name, block_outbound, lan_only, parked,"
                           "    blocked, creat_time)"
                           "  VALUES('a.exe', 'a', 0, 1, 0, 0, 0),"
                           "    ('b.exe', 'b', 1, 0, 1, 0, 0);"));
    ASSERT_TRUE(db.execute("PRAGMA user_version = 80;"));
}

// The DB of the version 81
void ConfMigrationTest::createDbWithoutScenarios(const QString &filePath)
{
    SqliteDb db(filePath);
    ASSERT_TRUE(db.open());
    ASSERT_TRUE(db.execute(FileUtil::readFileData(":/conf/migrations/1.sql")));
    ASSERT_TRUE(db.execute("DROP TABLE scenario;"
                           "INSERT INTO app_group(group_id, enabled, name) VALUES(1, 1, 'Old');"));
    ASSERT_TRUE(db.execute("PRAGMA user_version = 81;"));
}

// The DB of the version 20: the Programs' paths weren't normalized
void ConfMigrationTest::createDbWithDupApps(const QString &filePath)
{
    SqliteDb db(filePath);
    ASSERT_TRUE(db.open());
    ASSERT_TRUE(db.execute(FileUtil::readFileData(":/conf/migrations/1.sql")));
    ASSERT_TRUE(db.execute("INSERT INTO app(app_id, path, name, blocked, creat_time)"
                           "  VALUES(1, 'C:\\A.exe', 'a', 0, 0), (2, 'C:\\a.EXE', 'a', 0, 0),"
                           "    (3, 'C:\\B.exe', 'b', 0, 0);"
                           "INSERT INTO app_alert(app_id) VALUES(1), (2), (3);"));
    ASSERT_TRUE(db.execute("PRAGMA user_version = 20;"));
}

bool ConfMigrationTest::openDb(SqliteDb &db)
{
    auto opt = ConfMigration::migrateOptions();
    return db.openAndMigrate(opt);
}

QString ConfMigrationTest::blockInetApps(SqliteDb &db)
{
    return DbQuery(&db)
            .sql("SELECT group_concat(path || ':' || block_outbound || block_inet || parked"
                 "    ORDER BY path) FROM app;")
            .execute()
            .toString();
}

QString ConfMigrationTest::scenarios(SqliteDb &db)
{
    return DbQuery(&db)
            .sql("SELECT group_concat(scenario_id || ':' || name ORDER BY scenario_id)"
                 "  FROM scenario;")
            .execute()
            .toString();
}

TEST_F(ConfMigrationTest, blockInetMigrated)
{
    const QString filePath = m_tempDir.filePath("conf.db");
    ASSERT_NO_FATAL_FAILURE(createOldDb(filePath));

    SqliteDb db(filePath);
    ASSERT_TRUE(openDb(db));

    ASSERT_FALSE(db.columnNames("app").contains("lan_only"));
    ASSERT_EQ(blockInetApps(db), QString("a.exe:010,b.exe:101"));
}

TEST_F(ConfMigrationTest, blockInetImported)
{
    const QString oldFilePath = m_tempDir.filePath("old.db");
    ASSERT_NO_FATAL_FAILURE(createOldDb(oldFilePath));

    const QString newFilePath = m_tempDir.filePath("new.db");
    {
        SqliteDb newDb(newFilePath);
        ASSERT_TRUE(openDb(newDb));
        ASSERT_TRUE(newDb.execute("INSERT INTO app(path, name, block_inet, blocked, creat_time)"
                                  "  VALUES('c.exe', 'c', 1, 0, 0);"));
    }

    SqliteDb db(m_tempDir.filePath("conf.db"));
    ASSERT_TRUE(openDb(db));

    for (const QString &backupPath : { oldFilePath, newFilePath }) {
        ASSERT_TRUE(db.attach("backup", backupPath));
        ASSERT_TRUE(ConfAppBackup::importApps(&db, "backup"));
        ASSERT_TRUE(db.detach("backup"));
    }

    ASSERT_EQ(blockInetApps(db), QString("a.exe:010,b.exe:101,c.exe:010"));
}

TEST_F(ConfMigrationTest, dupAppsRemoved)
{
    IocContainer ioc;
    ioc.pinToThread();

    IniFileSettings settings(m_tempDir.filePath("test.ini"));
    ioc.set<FortSettings>(settings);

    const QString filePath = m_tempDir.filePath("conf.db");
    ASSERT_NO_FATAL_FAILURE(createDbWithDupApps(filePath));

    SqliteDb db(filePath);
    ASSERT_TRUE(openDb(db));

    // Any one of the duplicates stays
    ASSERT_EQ(DbQuery(&db)
                      .sql("SELECT group_concat(path ORDER BY path) FROM app;")
                      .execute()
                      .toString(),
            QString(R"(C:\a.exe,C:\b.exe)"));
    ASSERT_EQ(DbQuery(&db)
                      .sql("SELECT count(*) FROM app_alert JOIN app USING(app_id);")
                      .execute()
                      .toInt(),
            2);
    ASSERT_EQ(DbQuery(&db).sql("SELECT count(*) FROM app_alert;").execute().toInt(), 2);
}

TEST_F(ConfMigrationTest, scenariosMigrated)
{
    const QString filePath = m_tempDir.filePath("conf.db");
    ASSERT_NO_FATAL_FAILURE(createDbWithoutScenarios(filePath));

    SqliteDb db(filePath);
    ASSERT_TRUE(openDb(db));

    ASSERT_EQ(db.userVersion(), 84);
    ASSERT_EQ(scenarios(db), QString("1:"));
    ASSERT_EQ(DbQuery(&db).sql("SELECT name FROM app_group;").execute().toString(), QString("Old"));
}

TEST_F(ConfMigrationTest, scenariosImported)
{
    const char *const sqlSetupScenarios =
            "UPDATE scenario SET name = 'Home', groups_on_mask = 1;"
            "INSERT INTO scenario(scenario_id, name, mod_time) VALUES(2, 'Work', 0);";

    const QString oldFilePath = m_tempDir.filePath("old.db");
    ASSERT_NO_FATAL_FAILURE(createDbWithoutScenarios(oldFilePath));

    const QString newFilePath = m_tempDir.filePath("new.db");
    {
        SqliteDb newDb(newFilePath);
        ASSERT_TRUE(openDb(newDb));
        ASSERT_TRUE(newDb.execute(sqlSetupScenarios));
    }

    SqliteDb db(m_tempDir.filePath("conf.db"));
    ASSERT_TRUE(openDb(db));

    auto opt = ConfMigration::migrateOptions();
    opt.backupFilePath = newFilePath;
    ASSERT_TRUE(db.import(opt));
    ASSERT_EQ(scenarios(db), QString("1:Home,2:Work"));

    // The old backup has none: the current ones are of the replaced Groups
    opt.backupFilePath = oldFilePath;
    ASSERT_TRUE(db.import(opt));
    ASSERT_EQ(scenarios(db), QString("1:"));
}
