/*
 * vpn_db.c - base SQLite des regles VPN (IP et NGUID).
 *
 * C90 strict : commentaires uniquement, declarations en tete de bloc.
 * sqlite3.h n'est inclus que dans ce fichier ; vpn_db.h reste sans
 * dependance SQLite.
 *
 * Toutes les fonctions publiques sont appelees par le moteur, jamais par
 * le worker reseau. Aucune lecture de la base n'a lieu dans le worker.
 */

#include "vpn_db.h"
#include "../../sqlite/sqlite3.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

/* Chemin physique charge : 4096 octets couvrent les limites usuelles
 * (PATH_MAX sous Unix, chemins Windows courants). Si le chemin ne tient
 * pas, l'ouverture echoue avec le message public d'ouverture. */
#define VPN_DB_PATH_MAX 4096

typedef struct {
    VpnDbIpEntry ips[VPN_DB_MAX_ENTRIES];
    VpnDbGuidEntry guids[VPN_DB_MAX_ENTRIES];
    int ipCount;
    int guidCount;
} VpnDbSnapshot;

typedef struct {
    VpnDbSnapshot snapshot;
    VpnDbSnapshot next;
    sqlite3 *database;
    char loadedPath[VPN_DB_PATH_MAX];
    unsigned long generation;
} VpnDbState;

static VpnDbState g_db;

/*
 * Memoire statique du module (hors SQLite) :
 *   sizeof(VpnDbIpEntry)   = 120 octets sur les ABI 32/64 bits visees
 *   sizeof(VpnDbGuidEntry) = 148 octets
 *   un instantane = 4096*120 + 4096*148 + 2*4 = 1 097 736 octets
 *   deux instantanes = 2 195 472 octets
 *   etat (pointeur, chemin 4096, generation) : environ 4 104 octets
 * Total : 2 199 576 octets en 32 bits, 2 199 584 octets en 64 bits,
 * soit environ 2,10 Mio. Aucun instantane n'est sur la pile.
 */

static void VpnDbClearError(char *error, int errorSize)
{
    if (error && errorSize > 0) error[0] = '\0';
}

static int fail(char *error, int errorSize, const char *message)
{
    VpnUtil_Copy(error, errorSize, message);
    return 0;
}

/* Conversion INTEGER SQLite -> unsigned int, sans cast negatif hors
 * plage. Les deux formes historiques -1 et 4294967295 donnent
 * 0xFFFFFFFF ; la collision est detectee a la lecture des regles. */
static int VpnDbUnsignedIpv4(sqlite3_int64 stored, unsigned int *address)
{
    sqlite3_int64 offset;

    if (!address) return 0;
    if (stored < -((sqlite3_int64)2147483647) - 1 ||
        stored > (sqlite3_int64)0xFFFFFFFFU) {
        return 0;
    }
    if (stored >= 0) {
        *address = (unsigned int)stored;
        return 1;
    }
    offset = stored + ((sqlite3_int64)2147483647 + 1);
    *address = 0x80000000U + (unsigned int)offset;
    return 1;
}

static int VpnDbColumnIs(sqlite3_stmt *stmt, int column, const char *name)
{
    const unsigned char *text;
    int length;
    int nameLength;

    if (!stmt || !name) return 0;
    if (sqlite3_column_type(stmt, column) != SQLITE_TEXT) return 0;
    text = sqlite3_column_text(stmt, column);
    length = sqlite3_column_bytes(stmt, column);
    nameLength = (int)strlen(name);
    if (!text || length != nameLength) return 0;
    return memcmp(text, name, (size_t)nameLength) == 0;
}

static int VpnDbTableExists(sqlite3 *db, const char *name, int *exists)
{
    sqlite3_stmt *stmt = NULL;
    const unsigned char *type;
    int typeLength;
    int rc;
    int result = 0;

    if (exists) *exists = 0;
    rc = sqlite3_prepare_v2(db,
        "SELECT type FROM sqlite_master WHERE name=?1",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return 0;
    }
    rc = sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
    if (rc != SQLITE_OK) {
        sqlite3_finalize(stmt);
        return 0;
    }
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) {
        result = 1;
    } else if (rc == SQLITE_ROW) {
        type = sqlite3_column_text(stmt, 0);
        typeLength = sqlite3_column_bytes(stmt, 0);
        if (type && typeLength == 5 && memcmp(type, "table", 5) == 0) {
            if (exists) *exists = 1;
            result = 1;
        }
    }
    sqlite3_finalize(stmt);
    return result;
}

static int VpnDbSchema(sqlite3 *db, int create, char *error, int errorSize)
{
    int haveIps = 0;
    int haveGuids = 0;
    int rc;
    sqlite3_stmt *stmt = NULL;
    int hasId = 0;
    int hasIp1 = 0;
    int hasIp2 = 0;
    int hasType = 0;
    int hasReason = 0;
    int primaryId = 0;
    int hasNguid = 0;
    int hasGuidReason = 0;
    int primaryNguid = 0;

    if (!VpnDbTableExists(db, "ip_list", &haveIps) ||
        !VpnDbTableExists(db, "nguid_list", &haveGuids)) {
        return fail(error, errorSize,
            "VPN database table definitions are invalid.");
    }
    if (!haveIps || !haveGuids) {
        rc = sqlite3_prepare_v2(db,
            "SELECT 1 FROM sqlite_master WHERE type='table' "
            "AND name NOT LIKE 'sqlite_%' LIMIT 1",
            -1, &stmt, NULL);
        if (!create || haveIps || haveGuids || rc != SQLITE_OK) {
            if (stmt) sqlite3_finalize(stmt);
            return fail(error, errorSize,
                "VPN policy tables are missing or incomplete; existing data was retained.");
        }
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        stmt = NULL;
        if (rc != SQLITE_DONE) {
            return fail(error, errorSize,
                "VPN policy tables are missing or incomplete; existing data was retained.");
        }
    }
    rc = sqlite3_prepare_v2(db,
        "SELECT 1 FROM sqlite_master WHERE type='trigger' "
        "AND tbl_name IN ('ip_list','nguid_list') LIMIT 1",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return fail(error, errorSize,
            "VPN database rule tables must not have triggers.");
    }
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_DONE) {
        return fail(error, errorSize,
            "VPN database rule tables must not have triggers.");
    }
    if (!haveIps) {
        rc = sqlite3_exec(db,
            "CREATE TABLE ip_list ("
            "id INTEGER NOT NULL PRIMARY KEY,"
            "ip_1 INTEGER NOT NULL UNIQUE,"
            "ip_2 INTEGER,"
            "type VARCHAR(9) CHECK(type IN ('WHITELIST','BLACKLIST')) NOT NULL,"
            "reason VARCHAR(100) NOT NULL)",
            NULL, NULL, NULL);
        if (rc != SQLITE_OK) {
            return fail(error, errorSize,
                "VPN IP-rule table could not be created.");
        }
    }
    if (!haveGuids) {
        rc = sqlite3_exec(db,
            "CREATE TABLE nguid_list ("
            "nguid VARCHAR(40) PRIMARY KEY,"
            "reason VARCHAR(100) NOT NULL)",
            NULL, NULL, NULL);
        if (rc != SQLITE_OK) {
            return fail(error, errorSize,
                "VPN GUID-rule table could not be created.");
        }
    }
    rc = sqlite3_prepare_v2(db, "PRAGMA table_info(ip_list)",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return fail(error, errorSize,
            "VPN database schema cannot be inspected.");
    }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (VpnDbColumnIs(stmt, 1, "id")) {
            hasId = 1;
            if (sqlite3_column_int(stmt, 5) == 1) primaryId = 1;
        }
        if (VpnDbColumnIs(stmt, 1, "ip_1")) hasIp1 = 1;
        if (VpnDbColumnIs(stmt, 1, "ip_2")) hasIp2 = 1;
        if (VpnDbColumnIs(stmt, 1, "type")) hasType = 1;
        if (VpnDbColumnIs(stmt, 1, "reason")) hasReason = 1;
    }
    sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_DONE || !primaryId || !hasReason ||
        !hasId || !hasIp1 || !hasIp2 || !hasType) {
        return fail(error, errorSize,
            "VPN database schema is incompatible; existing data was retained.");
    }
    rc = sqlite3_prepare_v2(db, "PRAGMA table_info(nguid_list)",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return fail(error, errorSize,
            "VPN database schema cannot be inspected.");
    }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (VpnDbColumnIs(stmt, 1, "nguid")) {
            hasNguid = 1;
            if (sqlite3_column_int(stmt, 5) == 1) primaryNguid = 1;
        }
        if (VpnDbColumnIs(stmt, 1, "reason")) hasGuidReason = 1;
    }
    sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_DONE || !primaryNguid || !hasNguid ||
        !hasGuidReason) {
        return fail(error, errorSize,
            "VPN database schema is incompatible; existing data was retained.");
    }
    return 1;
}

static int VpnDbReadIps(sqlite3 *db, VpnDbSnapshot *out,
                        char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    sqlite3_int64 id64;
    unsigned int first;
    unsigned int last;
    VpnDbList list;
    const unsigned char *text;
    int length;
    int id;
    int i;
    int rc;
    int ok = 0;
    const char *message = "VPN database IP rules could not be read.";
    VpnDbIpEntry *entry;

    rc = sqlite3_prepare_v2(db,
        "SELECT id,ip_1,ip_2,type,reason FROM ip_list "
        "ORDER BY id LIMIT 4097",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return fail(error, errorSize, "VPN database schema is invalid.");
    }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (out->ipCount >= VPN_DB_MAX_ENTRIES) {
            message = "VPN database exceeds the 4096 IP-rule limit.";
            goto cleanup;
        }
        if (sqlite3_column_type(stmt, 0) != SQLITE_INTEGER) {
            message = "VPN database contains an invalid IP rule.";
            goto cleanup;
        }
        id64 = sqlite3_column_int64(stmt, 0);
        if (id64 <= 0 || id64 > (sqlite3_int64)INT_MAX) {
            message = "VPN database contains an invalid IP rule.";
            goto cleanup;
        }
        id = (int)id64;
        if (sqlite3_column_type(stmt, 1) != SQLITE_INTEGER ||
            !VpnDbUnsignedIpv4(sqlite3_column_int64(stmt, 1), &first)) {
            message = "VPN database contains an invalid IP rule.";
            goto cleanup;
        }
        last = first;
        if (sqlite3_column_type(stmt, 2) != SQLITE_NULL) {
            if (sqlite3_column_type(stmt, 2) != SQLITE_INTEGER ||
                !VpnDbUnsignedIpv4(sqlite3_column_int64(stmt, 2), &last)) {
                message = "VPN database contains an invalid IP range.";
                goto cleanup;
            }
        }
        if (first > last) {
            message = "VPN database contains duplicate or reversed IP rules.";
            goto cleanup;
        }
        for (i = 0; i < out->ipCount; ++i) {
            if (out->ips[i].id == id || out->ips[i].first == first) {
                message = "VPN database contains duplicate or reversed IP rules.";
                goto cleanup;
            }
        }
        text = sqlite3_column_text(stmt, 3);
        length = sqlite3_column_bytes(stmt, 3);
        if (!text || length != 9) {
            message = "VPN database contains an invalid list type.";
            goto cleanup;
        }
        if (memcmp(text, "WHITELIST", 9) == 0) {
            list = VPN_DB_LIST_WHITELIST;
        } else if (memcmp(text, "BLACKLIST", 9) == 0) {
            list = VPN_DB_LIST_BLACKLIST;
        } else {
            message = "VPN database contains an invalid list type.";
            goto cleanup;
        }
        entry = &out->ips[out->ipCount];
        entry->id = id;
        entry->list = list;
        entry->first = first;
        entry->last = last;
        text = sqlite3_column_text(stmt, 4);
        length = sqlite3_column_bytes(stmt, 4);
        if (!text || length <= 0 || length > VPN_DB_REASON_MAX) {
            message = "VPN database contains an invalid rule reason.";
            goto cleanup;
        }
        memcpy(entry->reason, text, (size_t)length);
        entry->reason[length] = '\0';
        if ((int)strlen(entry->reason) != length ||
            !VpnUtil_ValidReason(entry->reason)) {
            message = "VPN database contains an invalid rule reason.";
            goto cleanup;
        }
        ++out->ipCount;
    }
    if (rc != SQLITE_DONE) {
        message = "VPN database IP rules could not be read.";
        goto cleanup;
    }
    ok = 1;
cleanup:
    sqlite3_finalize(stmt);
    if (!ok) return fail(error, errorSize, message);
    return 1;
}

static int VpnDbReadGuids(sqlite3 *db, VpnDbSnapshot *out,
                          char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    const unsigned char *text;
    int length;
    int rc;
    int ok = 0;
    const char *message = "VPN database GUID rules could not be read.";
    VpnDbGuidEntry *entry;
    char normalized[VPNUTIL_NGUID_LEN + 1];

    rc = sqlite3_prepare_v2(db,
        "SELECT nguid,reason FROM nguid_list ORDER BY nguid LIMIT 4097",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return fail(error, errorSize,
            "VPN database GUID schema is invalid.");
    }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (out->guidCount >= VPN_DB_MAX_ENTRIES) {
            message = "VPN database exceeds the 4096 GUID-rule limit.";
            goto cleanup;
        }
        entry = &out->guids[out->guidCount];
        text = sqlite3_column_text(stmt, 0);
        length = sqlite3_column_bytes(stmt, 0);
        if (!text || length <= 0 || length > VPN_DB_GUID_MAX) {
            message = "VPN database contains an invalid GUID entry.";
            goto cleanup;
        }
        memcpy(entry->guid, text, (size_t)length);
        entry->guid[length] = '\0';
        if ((int)strlen(entry->guid) != length) {
            message = "VPN database contains an invalid GUID entry.";
            goto cleanup;
        }
        entry->legacy = VpnUtil_IsLegacyGuid(entry->guid);
        if (!entry->legacy &&
            !VpnUtil_NormalizeNguid(entry->guid, normalized,
                (int)sizeof(normalized))) {
            message = "VPN database contains an invalid GUID entry.";
            goto cleanup;
        }
        text = sqlite3_column_text(stmt, 1);
        length = sqlite3_column_bytes(stmt, 1);
        if (!text || length <= 0 || length > VPN_DB_REASON_MAX) {
            message = "VPN database contains an invalid GUID entry.";
            goto cleanup;
        }
        memcpy(entry->reason, text, (size_t)length);
        entry->reason[length] = '\0';
        if ((int)strlen(entry->reason) != length ||
            !VpnUtil_ValidReason(entry->reason)) {
            message = "VPN database contains an invalid GUID entry.";
            goto cleanup;
        }
        ++out->guidCount;
    }
    if (rc != SQLITE_DONE) {
        message = "VPN database GUID rules could not be read.";
        goto cleanup;
    }
    ok = 1;
cleanup:
    sqlite3_finalize(stmt);
    if (!ok) return fail(error, errorSize, message);
    return 1;
}

static int VpnDbReadSnapshot(sqlite3 *db, VpnDbSnapshot *out,
                             char *error, int errorSize)
{
    memset(out, 0, sizeof(*out));
    if (!VpnDbReadIps(db, out, error, errorSize)) return 0;
    if (!VpnDbReadGuids(db, out, error, errorSize)) return 0;
    return 1;
}

static int VpnDbWritable(char *error, int errorSize)
{
    if (!g_db.database) {
        return fail(error, errorSize,
            "VPN policy database is unavailable or disabled.");
    }
    return 1;
}

static int VpnDbBegin(char *error, int errorSize)
{
    if (!VpnDbWritable(error, errorSize)) return 0;
    if (sqlite3_exec(g_db.database, "BEGIN IMMEDIATE",
            NULL, NULL, NULL) != SQLITE_OK) {
        return fail(error, errorSize,
            "VPN database is busy or cannot be written; no changes saved.");
    }
    if (!VpnDbSchema(g_db.database, 0, error, errorSize)) {
        sqlite3_exec(g_db.database, "ROLLBACK", NULL, NULL, NULL);
        return 0;
    }
    return 1;
}

static int VpnDbRollback(char *error, int errorSize, const char *message)
{
    if (g_db.database) {
        sqlite3_exec(g_db.database, "ROLLBACK", NULL, NULL, NULL);
    }
    return fail(error, errorSize, message);
}

static int VpnDbCommit(char *error, int errorSize)
{
    if (!VpnDbSchema(g_db.database, 0, error, errorSize) ||
        !VpnDbReadSnapshot(g_db.database, &g_db.next,
            error, errorSize)) {
        sqlite3_exec(g_db.database, "ROLLBACK", NULL, NULL, NULL);
        return 0;
    }
    if (sqlite3_exec(g_db.database, "COMMIT",
            NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_exec(g_db.database, "ROLLBACK", NULL, NULL, NULL);
        return fail(error, errorSize,
            "VPN database write failed; no changes saved.");
    }
    g_db.snapshot = g_db.next;
    ++g_db.generation;
    return 1;
}

static int VpnDbOpenDatabase(const char *path, int create,
                             char *error, int errorSize)
{
    sqlite3 *candidate = NULL;
    VpnDbSnapshot *next = &g_db.next;
    int rc;
    int ok = 0;

    VpnDbClearError(error, errorSize);
    if (!path || path[0] == '\0') {
        return fail(error, errorSize,
            "VPN policy database path is empty.");
    }
    if (strlen(path) >= sizeof(g_db.loadedPath)) {
        return fail(error, errorSize,
            "VPN policy database could not be opened; existing data was retained.");
    }
    rc = sqlite3_open_v2(path, &candidate,
        SQLITE_OPEN_READWRITE |
        (create ? SQLITE_OPEN_CREATE : 0) |
        SQLITE_OPEN_NOFOLLOW,
        NULL);
    if (rc != SQLITE_OK) {
        if (candidate) sqlite3_close(candidate);
        return fail(error, errorSize,
            "VPN policy database could not be opened; existing data was retained.");
    }
    sqlite3_busy_timeout(candidate, 25);
    sqlite3_db_config(candidate, SQLITE_DBCONFIG_DEFENSIVE, 1, NULL);
    sqlite3_db_config(candidate, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, NULL);
    sqlite3_limit(candidate, SQLITE_LIMIT_LENGTH, 1024 * 1024);
    sqlite3_limit(candidate, SQLITE_LIMIT_SQL_LENGTH, 16384);

    if (sqlite3_exec(candidate, "BEGIN IMMEDIATE",
            NULL, NULL, NULL) == SQLITE_OK &&
        VpnDbSchema(candidate, create, error, errorSize) &&
        VpnDbReadSnapshot(candidate, next, error, errorSize) &&
        sqlite3_exec(candidate, "COMMIT",
            NULL, NULL, NULL) == SQLITE_OK) {
        ok = 1;
    }
    if (!ok) {
        sqlite3_exec(candidate, "ROLLBACK", NULL, NULL, NULL);
        sqlite3_close(candidate);
        if (error && errorSize > 0 && error[0] == '\0') {
            return fail(error, errorSize,
                "VPN policy database is busy or cannot be loaded.");
        }
        return 0;
    }
    if (g_db.database) {
        sqlite3_close(g_db.database);
    }
    g_db.database = candidate;
    VpnUtil_Copy(g_db.loadedPath, (int)sizeof(g_db.loadedPath), path);
    g_db.snapshot = *next;
    ++g_db.generation;
    return 1;
}

int VpnDb_Open(const char *path, char *error, int errorSize)
{
    VpnDbClearError(error, errorSize);
    return VpnDbOpenDatabase(path, 1, error, errorSize);
}

int VpnDb_Reload(char *error, int errorSize)
{
    VpnDbClearError(error, errorSize);
    if (!VpnDbWritable(error, errorSize)) return 0;
    return VpnDbOpenDatabase(g_db.loadedPath, 0, error, errorSize);
}

void VpnDb_Close(void)
{
    if (g_db.database) {
        sqlite3_close(g_db.database);
        g_db.database = NULL;
    }
    g_db.loadedPath[0] = '\0';
    memset(&g_db.snapshot, 0, sizeof(g_db.snapshot));
    ++g_db.generation;
}

VpnDbCounts VpnDb_Counts(void)
{
    VpnDbCounts result;
    int i;

    memset(&result, 0, sizeof(result));
    result.available = g_db.database != NULL;
    for (i = 0; i < g_db.snapshot.ipCount; ++i) {
        if (g_db.snapshot.ips[i].list == VPN_DB_LIST_WHITELIST) {
            ++result.whitelist;
        } else {
            ++result.blacklist;
        }
    }
    for (i = 0; i < g_db.snapshot.guidCount; ++i) {
        if (g_db.snapshot.guids[i].legacy) {
            ++result.legacyGuids;
        } else {
            ++result.guids;
        }
    }
    return result;
}

unsigned long VpnDb_Revision(void)
{
    return g_db.generation;
}

VpnDbDecision VpnDb_LookupIp(unsigned int address)
{
    const VpnDbIpEntry *rule;
    VpnDbDecision result = VPN_DB_DECISION_NONE;
    int i;

    for (i = 0; i < g_db.snapshot.ipCount; ++i) {
        rule = &g_db.snapshot.ips[i];
        if (address < rule->first || address > rule->last) continue;
        if (rule->list == VPN_DB_LIST_WHITELIST) {
            return VPN_DB_DECISION_WHITELIST;
        }
        result = VPN_DB_DECISION_BLACKLIST;
    }
    return result;
}

int VpnDb_ContainsGuid(const char *guid)
{
    char normalized[VPNUTIL_NGUID_LEN + 1];
    char entryNormalized[VPNUTIL_NGUID_LEN + 1];
    int i;

    if (!VpnUtil_NormalizeNguid(guid, normalized,
            (int)sizeof(normalized))) {
        return 0;
    }
    for (i = 0; i < g_db.snapshot.guidCount; ++i) {
        if (g_db.snapshot.guids[i].legacy) continue;
        if (!VpnUtil_NormalizeNguid(g_db.snapshot.guids[i].guid,
                entryNormalized, (int)sizeof(entryNormalized))) {
            continue;
        }
        if (strcmp(normalized, entryNormalized) == 0) return 1;
    }
    return 0;
}

int VpnDb_ListIps(VpnDbList list, int page, VpnDbIpEntry *entries,
                  int maxEntries, int *total, char *error, int errorSize)
{
    const VpnDbIpEntry *rule;
    int i;
    int count;
    int pages;
    int start;
    int index;
    int written;

    VpnDbClearError(error, errorSize);
    if (!total) return 0;
    *total = 0;
    if (!entries || maxEntries <= 0) return 0;
    if (!VpnDbWritable(error, errorSize)) return 0;
    count = 0;
    for (i = 0; i < g_db.snapshot.ipCount; ++i) {
        if (g_db.snapshot.ips[i].list == list) ++count;
    }
    *total = count;
    pages = count ? (count + VPN_DB_PAGE_SIZE - 1) / VPN_DB_PAGE_SIZE : 1;
    if (page < 1 || page > pages) {
        *total = 0;
        return fail(error, errorSize, "Invalid page number.");
    }
    start = (page - 1) * VPN_DB_PAGE_SIZE;
    index = 0;
    written = 0;
    for (i = 0; i < g_db.snapshot.ipCount && written < maxEntries; ++i) {
        rule = &g_db.snapshot.ips[i];
        if (rule->list != list) continue;
        if (index >= start && written < VPN_DB_PAGE_SIZE) {
            entries[written] = *rule;
            ++written;
        }
        ++index;
    }
    return 1;
}

int VpnDb_ListGuids(int page, VpnDbGuidEntry *entries, int maxEntries,
                    int *total, char *error, int errorSize)
{
    const VpnDbGuidEntry *entry;
    int i;
    int count;
    int pages;
    int start;
    int written;

    VpnDbClearError(error, errorSize);
    if (!total) return 0;
    *total = 0;
    if (!entries || maxEntries <= 0) return 0;
    if (!VpnDbWritable(error, errorSize)) return 0;
    count = g_db.snapshot.guidCount;
    *total = count;
    pages = count ? (count + VPN_DB_PAGE_SIZE - 1) / VPN_DB_PAGE_SIZE : 1;
    if (page < 1 || page > pages) {
        *total = 0;
        return fail(error, errorSize, "Invalid page number.");
    }
    start = (page - 1) * VPN_DB_PAGE_SIZE;
    written = 0;
    for (i = start;
         i < count && written < maxEntries && written < VPN_DB_PAGE_SIZE;
         ++i) {
        entry = &g_db.snapshot.guids[i];
        entries[written] = *entry;
        ++written;
    }
    return 1;
}

int VpnDb_AddIp(VpnDbList list, unsigned int first, unsigned int last,
                int hasLast, const char *reason, int *id,
                char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    sqlite3_int64 inserted;
    const char *type;
    int rc;

    VpnDbClearError(error, errorSize);
    if (id) *id = 0;
    if (!id) return 0;
    if (hasLast && first > last) {
        return fail(error, errorSize,
            "The first IPv4 address must not exceed the last.");
    }
    if (!VpnUtil_ValidReason(reason)) {
        return fail(error, errorSize,
            "A reason of 1 to 100 printable bytes is required.");
    }
    if (!VpnDbBegin(error, errorSize)) return 0;
    rc = sqlite3_prepare_v2(g_db.database,
        "INSERT INTO ip_list(ip_1,ip_2,type,reason) VALUES(?1,?2,?3,?4)",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be prepared.");
    }
    type = list == VPN_DB_LIST_WHITELIST ? "WHITELIST" : "BLACKLIST";
    rc = sqlite3_bind_int64(stmt, 1,
        (sqlite3_int64)VpnUtil_SignedIpv4(first));
    if (rc == SQLITE_OK) {
        if (hasLast) {
            rc = sqlite3_bind_int64(stmt, 2,
                (sqlite3_int64)VpnUtil_SignedIpv4(last));
        } else {
            rc = sqlite3_bind_null(stmt, 2);
        }
    }
    if (rc == SQLITE_OK) {
        rc = sqlite3_bind_text(stmt, 3, type, -1, SQLITE_STATIC);
    }
    if (rc == SQLITE_OK) {
        rc = sqlite3_bind_text(stmt, 4, reason, -1, SQLITE_TRANSIENT);
    }
    if (rc != SQLITE_OK) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be prepared.");
    }
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be saved; its starting address may already exist.");
    }
    inserted = sqlite3_last_insert_rowid(g_db.database);
    rc = sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_OK) {
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be saved; its starting address may already exist.");
    }
    if (inserted <= 0 || inserted > (sqlite3_int64)INT_MAX) {
        return VpnDbRollback(error, errorSize,
            "VPN rule ID limit reached.");
    }
    if (!VpnDbCommit(error, errorSize)) return 0;
    *id = (int)inserted;
    return 1;
}

int VpnDb_RemoveIp(VpnDbList list, int id, char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    const char *type;
    int rc;
    int changes;

    VpnDbClearError(error, errorSize);
    if (id <= 0) {
        return fail(error, errorSize, "A positive entry ID is required.");
    }
    if (!VpnDbBegin(error, errorSize)) return 0;
    rc = sqlite3_prepare_v2(g_db.database,
        "DELETE FROM ip_list WHERE id=?1 AND type=?2",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be prepared.");
    }
    type = list == VPN_DB_LIST_WHITELIST ? "WHITELIST" : "BLACKLIST";
    rc = sqlite3_bind_int(stmt, 1, id);
    if (rc == SQLITE_OK) {
        rc = sqlite3_bind_text(stmt, 2, type, -1, SQLITE_STATIC);
    }
    if (rc != SQLITE_OK) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be prepared.");
    }
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be removed.");
    }
    changes = sqlite3_changes(g_db.database);
    rc = sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_OK) {
        return VpnDbRollback(error, errorSize,
            "VPN IP rule could not be removed.");
    }
    if (changes != 1) {
        return VpnDbRollback(error, errorSize,
            "Entry ID was not found in this list.");
    }
    return VpnDbCommit(error, errorSize);
}

int VpnDb_AddGuid(const char *guid, const char *reason,
                  char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    char normalized[VPNUTIL_NGUID_LEN + 1];
    int rc;
    int changes;

    VpnDbClearError(error, errorSize);
    if (!VpnUtil_NormalizeNguid(guid, normalized,
            (int)sizeof(normalized))) {
        return fail(error, errorSize,
            "Use a complete 32-character Nitmod NGUID.");
    }
    if (!VpnUtil_ValidReason(reason)) {
        return fail(error, errorSize,
            "A reason of 1 to 100 printable bytes is required.");
    }
    if (!VpnDbBegin(error, errorSize)) return 0;
    rc = sqlite3_prepare_v2(g_db.database,
        "INSERT INTO nguid_list(nguid,reason) SELECT ?1,?2 "
        "WHERE NOT EXISTS(SELECT 1 FROM nguid_list WHERE lower(nguid)=?1)",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be prepared.");
    }
    rc = sqlite3_bind_text(stmt, 1, normalized, -1, SQLITE_TRANSIENT);
    if (rc == SQLITE_OK) {
        rc = sqlite3_bind_text(stmt, 2, reason, -1, SQLITE_TRANSIENT);
    }
    if (rc != SQLITE_OK) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be prepared.");
    }
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be saved or already exists.");
    }
    changes = sqlite3_changes(g_db.database);
    rc = sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_OK || changes != 1) {
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be saved or already exists.");
    }
    return VpnDbCommit(error, errorSize);
}

int VpnDb_RemoveGuid(const char *guid, char *error, int errorSize)
{
    sqlite3_stmt *stmt = NULL;
    char normalized[VPNUTIL_NGUID_LEN + 1];
    char upperGuid[VPN_DB_GUID_MAX + 1];
    char c;
    int i;
    int rc;
    int changes;

    VpnDbClearError(error, errorSize);
    if (!VpnUtil_NormalizeNguid(guid, normalized,
            (int)sizeof(normalized)) &&
        !VpnUtil_IsLegacyGuid(guid)) {
        return fail(error, errorSize,
            "Use a complete native or retained legacy GUID.");
    }
    i = 0;
    while (guid[i] && i < VPN_DB_GUID_MAX) {
        c = guid[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        upperGuid[i] = c;
        ++i;
    }
    upperGuid[i] = '\0';
    if (!VpnDbBegin(error, errorSize)) return 0;
    rc = sqlite3_prepare_v2(g_db.database,
        "DELETE FROM nguid_list WHERE upper(nguid)=?1",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        if (stmt) sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be prepared.");
    }
    rc = sqlite3_bind_text(stmt, 1, upperGuid, -1, SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry could not be prepared.");
    }
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry was not found or could not be removed.");
    }
    changes = sqlite3_changes(g_db.database);
    rc = sqlite3_finalize(stmt);
    stmt = NULL;
    if (rc != SQLITE_OK || changes < 1) {
        return VpnDbRollback(error, errorSize,
            "VPN GUID entry was not found or could not be removed.");
    }
    return VpnDbCommit(error, errorSize);
}
