/* Reconstruit depuis nitrox_InitMailsTable (@0021a050), nitmod 2.3.5 x86_64. */

extern int adminSystemEnabled;                /* DAT_030882f0 */
void nitrox_SQLite_InitMailsTable(void);

void nitrox_InitMailsTable(void)
{
    if (!adminSystemEnabled) return;
    nitrox_SQLite_InitMailsTable();
}
