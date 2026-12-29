/* test.c - the validation checklist of the report (Table 4.2), run against server.c */
#define TESTING
#include "../server.c"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static void empty_hostel(int students, const int *cgpa, int rooms) {
    char usn[16];
    while (undo_top) pop_snapshot();
    seed_database();
    db.nstudents = db.nrooms = 0;
    memset(db.pairs, 0, sizeof db.pairs);
    memset(db.edge, 0, sizeof db.edge);
    for (int i = 0; i < students; i++) { snprintf(usn, 16, "1RV25T%03d", i); add_student(usn, usn, "T", cgpa ? cgpa[i] : 500 + i * 37 % 500, "secret1"); }
    for (int i = 0; i < rooms; i++) { Room r = {(char)('A' + i / 50), 100 + i % 50}; db.rooms[db.nrooms++] = r; }
    rebuild_indexes();
}
/* The invariants of section 3.3 */
static void check_invariants(void) {
    int groups_of[MAX_STUDENTS] = {0}, room_used[MAX_ROOMS] = {0}, waiting = 0, used = 0, ok = 1;
    for (int g = 0; g < MAX_PAIRS; g++) {
        const Pair *p = &db.pairs[g];
        if (!p->active) continue;
        groups_of[p->a]++;
        if (p->b != p->a) groups_of[p->b]++;
        if (p->room != NONE) { ok &= !room_used[p->room]++; used++; ok &= !p->waiting; }
        else { waiting++; ok &= p->waiting >= 1; }
    }
    for (int s = 0; s < db.nstudents; s++) ok &= groups_of[s] == 1;
    CHECK(ok);
    CHECK(!waiting || used == db.nrooms);               /* nobody waits while a room is empty */
    CHECK(waitlist.size == waiting);
}
static void pair_up(int a, int b, int c1, int c2, int c3, long long when) {
    int c[3] = {c1, c2, c3};
    CHECK(!send_invite(a, b)); CHECK(!accept_invite(b, a));
    CHECK(!submit_choices(a, c)); CHECK(!confirm_choices(b));
    db.pairs[pair_of(a)].submitted = when;
}

int main(void) {
    snprintf(data_file, sizeof data_file, "test-hostel.bin");
    snprintf(temp_file, sizeof temp_file, "test-hostel.tmp");
    unsigned char d[32];
    sha256((const unsigned char *)"abc", 3, d);
    CHECK(d[0] == 0xba && d[1] == 0x78 && d[31] == 0xad);

    /* sample data matches section 1.5 */
    seed_database(); rebuild_indexes();
    CHECK(db.nstudents == 20 && db.nrooms == 30 && room_from_name("A101") == 0 && room_from_name("b210") == 19 && room_from_name("C310") == 29);
    CHECK(room_from_name("A111") == NONE && room_from_name("") == NONE && room_from_name("A1x") == NONE);
    for (int s = 0; s < 20; s++) CHECK(find_student(db.students[s].usn) == s);

    /* worked example, Table 4.1 */
    int ex[6] = {980, 920, 870, 810, 740, 690};
    empty_hostel(6, ex, 10);
    CHECK(run_allocation() != NULL);                    /* still open */
    CHECK(!close_applications() && !run_allocation());
    CHECK(partner_of(pair_of(2), 2) == 3 && db.pairs[pair_of(2)].rank == 1 && cgpa_sum(pair_of(2)) == 1680);
    CHECK(partner_of(pair_of(0), 0) == 5 && db.pairs[pair_of(0)].rank == 2);
    CHECK(partner_of(pair_of(1), 1) == 4 && db.pairs[pair_of(1)].rank == 3);
    check_invariants();

    /* requests */
    empty_hostel(5, NULL, 5);
    CHECK(send_invite(0, 0) && send_invite(0, NONE));
    CHECK(!send_invite(0, 1) && send_invite(0, 1) && send_invite(1, 0) && send_invite(0, 2));
    CHECK(accept_invite(2, 0) && !send_invite(2, 1) && !accept_invite(1, 0));
    CHECK(pair_of(0) == pair_of(1) && pair_of(0) != NONE && db.edge[2][1] == 0);
    CHECK(send_invite(2, 1) && !send_invite(2, 3) && !drop_invite(3, 2) && drop_invite(3, 2));

    /* choices need three different valid rooms and the partner's confirmation */
    int bad1[3] = {0, 0, 1}, bad2[3] = {0, 1, 5}, bad3[3] = {0, 1, NONE}, good[3] = {2, 1, 0};
    CHECK(submit_choices(0, bad1) && submit_choices(0, bad2) && submit_choices(0, bad3) && submit_choices(4, good));
    CHECK(!submit_choices(0, good) && confirm_choices(0) && !confirm_choices(1) && confirm_choices(1));

    /* separating needs both */
    CHECK(answer_dissolve(0, 1) && !ask_dissolve(0) && ask_dissolve(1) && answer_dissolve(0, 1));
    CHECK(!answer_dissolve(1, 0) && pair_of(0) != NONE && !ask_dissolve(0) && !answer_dissolve(1, 1) && pair_of(0) == NONE && pair_of(1) == NONE);

    /* same rooms wanted by several pairs; equal sums decided by time, then index */
    int eq[8] = {800, 800, 800, 800, 800, 800, 900, 900};
    empty_hostel(8, eq, 4);
    pair_up(0, 1, 0, 1, 2, 200); pair_up(2, 3, 0, 1, 2, 100); pair_up(4, 5, 0, 1, 2, 200); pair_up(6, 7, 0, 1, 2, 300);
    CHECK(!close_applications() && !run_allocation());
    CHECK(db.pairs[3].room == 0 && db.pairs[1].room == 1 && db.pairs[0].room == 2 && db.pairs[2].room == 3 && db.pairs[2].via == VIA_FALLBACK);
    check_invariants();

    /* odd count gives one singleton; more groups than rooms gives an ordered waitlist */
    empty_hostel(21, NULL, 4);
    pair_up(0, 1, 3, 2, 1, 5);
    static Database before;
    CHECK(!close_applications());
    before = db;
    CHECK(!run_allocation() && run_allocation());
    check_invariants();
    int single = 0;
    for (int g = 0; g < MAX_PAIRS; g++) single += db.pairs[g].active && db.pairs[g].a == db.pairs[g].b;
    CHECK(single == 1 && waitlist.size == 7 && db.pairs[waitlist.front->index].rank < db.pairs[waitlist.front->next->index].rank);
    CHECK(send_invite(2, 3) && add_room("A300") && remove_room(0));
    static Database result;
    result = db;
    CHECK(!undo_allocation() && !memcmp(&db, &before, sizeof db) && undo_allocation() && !run_allocation());
    CHECK(waitlist.size == 7);

    /* restart: same records, indexes rebuilt; undo still possible without a snapshot */
    for (int g = 0; g < MAX_PAIRS; g++) CHECK(db.pairs[g].room == result.pairs[g].room);
    CHECK(save_database());
    result = db;
    memset(&db, 0, sizeof db);
    while (undo_top) { undo_top = undo_top->below; undo_depth = 0; }
    CHECK(load_database() == 1 && !memcmp(&db, &result, sizeof db));
    rebuild_indexes();
    CHECK(waitlist.size == 7 && !undo_allocation() && pair_of(0) == 0 && pair_of(5) == NONE && !db.allocated && !run_allocation());
    check_invariants();
    undo_allocation();

    /* rooms: choices follow their room when others are added or removed */
    CHECK(!add_room("a100") == 0 && !add_room("A199") && !add_room("0") == 0);
    int first = db.pairs[0].choice[0];
    char w = db.rooms[first].wing; int num = db.rooms[first].number;
    CHECK(!remove_room(0) && db.rooms[db.pairs[0].choice[0]].number == num && db.rooms[db.pairs[0].choice[0]].wing == w);
    CHECK(!remove_room(db.pairs[0].choice[1]) && !db.pairs[0].confirmed && db.pairs[0].proposed_by == NONE);

    /* full hostel, expired deadline */
    empty_hostel(100, NULL, 100);
    CHECK(register_student("1RV25ZZZ", "Late", "T", 900, "secret1") && add_room("Z100"));
    db.deadline = (long long)time(NULL) - 1;
    CHECK(!applications_open() && send_invite(0, 1) && !run_allocation());
    check_invariants();
    empty_hostel(1, NULL, 1);
    CHECK(!close_applications() && !run_allocation() && db.pairs[0].a == db.pairs[0].b && db.pairs[0].room == 0);
    CHECK(set_deadline((long long)time(NULL) + 99) && !undo_allocation() && set_deadline(5) && !set_deadline((long long)time(NULL) + 99) && applications_open());
    CHECK(register_student("bad usn!", "x", "x", 1, "secret1") && register_student("1RV25NEW", "", "x", 1, "secret1") && register_student("1RV25NEW", "x", "x", 1001, "secret1"));
    CHECK(!register_student(" 1rv25new", "=1+1 \"x\"", "x", 1000, "secret1") && register_student("1RV25NEW", "x", "x", 1, "secret1") && find_student("1rv25NEW") == 1);

    /* CSV formula prefix */
    Buf b = {0};
    export_csv(&b);
    CHECK(strstr(b.s, "\"'=1+1 \"\"x\"\"\"") != NULL);
    free(b.s);

    /* a damaged file is refused */
    FILE *f = fopen(data_file, "wb"); fputs("HOSTEL1", f); fclose(f);
    CHECK(load_database() == -1);
    remove(data_file);
    CHECK(load_database() == 0);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
