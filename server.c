/* server.c - Smart Hostel Room Allocation System
 *
 * One C program holds the data, the rules, the allocation and the web server.
 * The browser only displays what this file decides.
 *
 *   Part 1  Records            arrays of structures, request matrix
 *   Part 2  Data structures    hash table, linked lists, max heap, queue, stack
 *   Part 3  Saving             data/hostel.bin
 *   Part 4  Student rules      register, invite, accept, choices, dissolve
 *   Part 5  Allocation         insertion sort, pairing, heap, two passes, undo
 *   Part 6  Office rules       deadline, rooms
 *   Part 7  Web server         sessions, JSON, CSV, sockets
 */
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <direct.h>
#include <io.h>
typedef SOCKET Socket;
#define close_socket closesocket
#define change_dir _chdir
#define make_dir(p) _mkdir(p)
#define flush_to_disk(f) _commit(_fileno(f))
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Socket;
#define INVALID_SOCKET (-1)
#define close_socket close
#define change_dir chdir
#define make_dir(p) mkdir(p, 0700)
#define flush_to_disk(f) fsync(fileno(f))
#endif
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ======================================================================
 * Part 1: Records
 * ====================================================================== */
#define MAX_STUDENTS 100
#define MAX_ROOMS    100
#define MAX_PAIRS    100
#define CHOICES      3
#define NONE         (-1)

typedef struct {
    char usn[16], name[48], branch[16];
    int  cgpa;                      /* hundredths: 9.13 is stored as 913 */
    unsigned char salt[16], digest[32];
} Student;

typedef struct { char wing; int number; } Room;   /* two beds; floor = number / 100 */

/* A group: two students, or one student stored twice (a singleton). */
enum { VIA_NOTHING = 0, VIA_FALLBACK = 4, VIA_WAITLIST = 5 };  /* 1 to 3 = that choice */
typedef struct {
    int a, b, active;
    int generated;                  /* made by the allocation, not by the students */
    int choice[CHOICES], proposed_by, confirmed;
    long long submitted;            /* when the choices were confirmed */
    int room, waiting, rank, via;   /* results */
} Pair;

/* Values in the request matrix. edge[u][v] is an action by u that v must answer. */
enum { EDGE_NONE = 0, EDGE_INVITE = 1, EDGE_DISSOLVE = 2 };

typedef struct {
    char magic[8];
    int  size;                      /* sizeof(Database): refuses files from another layout */
    int  nstudents, nrooms;
    Student students[MAX_STUDENTS];
    Room    rooms[MAX_ROOMS];
    Pair    pairs[MAX_PAIRS];
    unsigned char edge[MAX_STUDENTS][MAX_STUDENTS];
    unsigned char office_salt[16], office_digest[32];
    long long deadline;
    int closed, allocated;
} Database;

static Database db;
static char data_file[64] = "data/hostel.bin", temp_file[64] = "data/hostel.tmp";

static void *allocate_memory(size_t n) {
    void *p = calloc(1, n);
    if (!p) { fprintf(stderr, "Out of memory\n"); exit(1); }
    return p;
}

/* ======================================================================
 * Part 2: Data structures
 * ====================================================================== */

/* ---------- Hash table: USN -> student index, linear probing ----------
 * 257 is prime and at most 100 slots are used, so the load factor stays
 * below 0.39. Expected lookup O(1), worst case O(S). */
#define HASH_SLOTS 257
static int hash_slot[HASH_SLOTS];

static int hash_home(const char *usn) {
    unsigned h = 5381;
    while (*usn) h = h * 33 + (unsigned char)*usn++;
    return (int)(h % HASH_SLOTS);
}
static void hash_insert(int student) {
    int i = hash_home(db.students[student].usn);
    while (hash_slot[i] != NONE) i = (i + 1) % HASH_SLOTS;
    hash_slot[i] = student;
}
static int hash_find(const char *usn) {
    for (int i = hash_home(usn); hash_slot[i] != NONE; i = (i + 1) % HASH_SLOTS)
        if (!strcmp(db.students[hash_slot[i]].usn, usn)) return hash_slot[i];
    return NONE;
}

/* ---------- Linked list and FIFO queue of indexes ---------- */
typedef struct Node { int index; struct Node *next; } Node;
typedef struct { Node *front, *rear; int size; } Queue;

static void enqueue(Queue *q, int index) {              /* O(1) */
    Node *n = allocate_memory(sizeof *n);
    n->index = index;
    if (q->rear) q->rear->next = n; else q->front = n;
    q->rear = n;
    q->size++;
}
static int dequeue(Queue *q) {                          /* O(1) */
    Node *n = q->front;
    if (!n) return NONE;
    int index = n->index;
    q->front = n->next;
    if (!q->front) q->rear = NULL;
    q->size--;
    free(n);
    return index;
}
static void empty_queue(Queue *q) { while (q->front) dequeue(q); }

static Queue student_list;          /* walked for search, statistics and CSV */
static Queue room_list;             /* rooms in wing and number order */
static Queue waitlist;              /* groups without a room, first in line first */

/* ---------- Max heap of group indexes ----------
 * Children of i are 2i+1 and 2i+2, its parent is (i-1)/2. */
typedef struct { int item[MAX_PAIRS], size; } Heap;

static int cgpa_sum(int g) {
    const Pair *p = &db.pairs[g];
    /* A singleton counts twice, so that everyone is compared on the same scale. */
    return db.students[p->a].cgpa + db.students[p->b].cgpa;
}
/* Priority rule: larger CGPA sum, then earlier submission, then lower index. */
static int goes_before(int g, int h) {
    int sg = cgpa_sum(g), sh = cgpa_sum(h);
    if (sg != sh) return sg > sh;
    if (db.pairs[g].submitted != db.pairs[h].submitted)
        return db.pairs[g].submitted < db.pairs[h].submitted;
    return g < h;
}
static void heap_push(Heap *h, int g) {                 /* O(log P) */
    int i = h->size++;
    while (i > 0 && goes_before(g, h->item[(i - 1) / 2])) {
        h->item[i] = h->item[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    h->item[i] = g;
}
static int heap_pop(Heap *h) {                          /* O(log P) */
    if (!h->size) return NONE;
    int top = h->item[0], last = h->item[--h->size], i = 0;
    for (;;) {
        int child = 2 * i + 1;
        if (child >= h->size) break;
        if (child + 1 < h->size && goes_before(h->item[child + 1], h->item[child])) child++;
        if (!goes_before(h->item[child], last)) break;
        h->item[i] = h->item[child];
        i = child;
    }
    h->item[i] = last;
    return top;
}

/* ---------- Stack of database snapshots, for undo ---------- */
typedef struct Snapshot { Database copy; struct Snapshot *below; } Snapshot;
static Snapshot *undo_top;
static int undo_depth;

static void push_snapshot(void) {
    Snapshot *s = allocate_memory(sizeof *s);
    s->copy = db;
    s->below = undo_top;
    undo_top = s;
    undo_depth++;
}
static int pop_snapshot(void) {
    Snapshot *s = undo_top;
    if (!s) return 0;
    db = s->copy;
    undo_top = s->below;
    undo_depth--;
    free(s);
    return 1;
}

/* Indexes are never saved. They are rebuilt from the records, so they cannot go stale. */
static void rebuild_indexes(void) {
    for (int i = 0; i < HASH_SLOTS; i++) hash_slot[i] = NONE;
    empty_queue(&student_list);
    empty_queue(&room_list);
    empty_queue(&waitlist);
    for (int s = 0; s < db.nstudents; s++) { hash_insert(s); enqueue(&student_list, s); }
    for (int r = 0; r < db.nrooms; r++) enqueue(&room_list, r);
    for (int place = 1; place <= MAX_PAIRS; place++)
        for (int g = 0; g < MAX_PAIRS; g++)
            if (db.pairs[g].active && db.pairs[g].waiting == place) enqueue(&waitlist, g);
}

/* ======================================================================
 * Part 3: Passwords, saving and the sample data
 * ====================================================================== */
#ifdef _WIN32
static int random_bytes(unsigned char *out, size_t n) {
    return BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}
static void sha256(const unsigned char *data, size_t n, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) ||
        BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) ||
        BCryptHashData(hash, (PUCHAR)data, (ULONG)n, 0) ||
        BCryptFinishHash(hash, out, 32, 0)) { fprintf(stderr, "SHA-256 failed\n"); exit(1); }
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
}
#else
#include "posix.h"
#endif

static void digest_password(const unsigned char salt[16], const char *password, unsigned char out[32]) {
    unsigned char text[16 + 64];
    size_t n = strlen(password);
    if (n > 64) n = 64;
    memcpy(text, salt, 16);
    memcpy(text + 16, password, n);
    sha256(text, 16 + n, out);
}
static void set_password(unsigned char salt[16], unsigned char digest[32], const char *password) {
    if (!random_bytes(salt, 16)) { fprintf(stderr, "No random numbers\n"); exit(1); }
    digest_password(salt, password, digest);
}
static int password_matches(const unsigned char salt[16], const unsigned char digest[32], const char *password) {
    unsigned char now[32];
    int different = 0;
    digest_password(salt, password, now);
    for (int i = 0; i < 32; i++) different |= now[i] ^ digest[i];
    return !different;
}

/* Write a complete new file first, then swap it in. */
static int save_database(void) {
    FILE *f = fopen(temp_file, "wb");
    if (!f) return 0;
    int ok = fwrite(&db, sizeof db, 1, f) == 1 && !fflush(f) && !flush_to_disk(f);
    if (fclose(f)) ok = 0;
    if (!ok) return 0;
#ifdef _WIN32
    return MoveFileExA(temp_file, data_file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(temp_file, data_file) == 0;
#endif
}
/* 1 = loaded, 0 = no file yet, -1 = the file cannot be used */
static int load_database(void) {
    static Database in;
    FILE *f = fopen(data_file, "rb");
    if (!f) return 0;
    size_t n = fread(&in, 1, sizeof in, f);
    int extra = fgetc(f) != EOF;
    fclose(f);
    if (n != sizeof in || extra || memcmp(in.magic, "HOSTEL1", 8) || in.size != (int)sizeof in ||
        in.nstudents < 0 || in.nstudents > MAX_STUDENTS || in.nrooms < 0 || in.nrooms > MAX_ROOMS) return -1;
    for (int g = 0; g < MAX_PAIRS; g++) {
        const Pair *p = &in.pairs[g];
        if (!p->active) continue;
        if (p->a < 0 || p->a >= in.nstudents || p->b < 0 || p->b >= in.nstudents || p->room >= in.nrooms) return -1;
        for (int c = 0; c < CHOICES; c++) if (p->choice[c] >= in.nrooms) return -1;
    }
    db = in;
    return 1;
}

static int pair_of(int student) {
    for (int g = 0; g < MAX_PAIRS; g++)
        if (db.pairs[g].active && (db.pairs[g].a == student || db.pairs[g].b == student)) return g;
    return NONE;
}
static int partner_of(int g, int student) { return db.pairs[g].a == student ? db.pairs[g].b : db.pairs[g].a; }

static int create_pair(int a, int b, int generated) {
    for (int g = 0; g < MAX_PAIRS; g++) {
        Pair *p = &db.pairs[g];
        if (p->active) continue;
        memset(p, 0, sizeof *p);
        p->a = a;
        p->b = b;
        p->active = 1;
        p->generated = generated;
        p->proposed_by = p->room = NONE;
        for (int c = 0; c < CHOICES; c++) p->choice[c] = NONE;
        return g;
    }
    return NONE;                    /* cannot happen: at most one group per student */
}
static void add_student(const char *usn, const char *name, const char *branch, int cgpa, const char *password) {
    Student *s = &db.students[db.nstudents];
    memset(s, 0, sizeof *s);
    snprintf(s->usn, sizeof s->usn, "%s", usn);
    snprintf(s->name, sizeof s->name, "%s", name);
    snprintf(s->branch, sizeof s->branch, "%s", branch);
    s->cgpa = cgpa;
    set_password(s->salt, s->digest, password);
    db.nstudents++;
}

/* Twenty fictional students and thirty illustrative rooms. The six students
 * without a roommate have the CGPAs of the worked example in the report. */
static void seed_database(void) {
    static const struct { const char *name, *branch; int cgpa; } S[20] = {
        {"Aarav Kulkarni", "CSE", 936}, {"Ishaan Bhat", "CSE", 918},   {"Rohit Hegde", "ISE", 902},
        {"Varun Shenoy", "ISE", 894},   {"Kabir Anand", "ECE", 881},   {"Neel Joshi", "ECE", 907},
        {"Siddharth Rao", "ME", 845},   {"Tejas Gowda", "ME", 862},    {"Arnav Pai", "CSE", 858},
        {"Dhruv Kamath", "CSE", 849},   {"Mihir Desai", "CV", 791},    {"Omkar Patil", "CV", 806},
        {"Yuvan Reddy", "EEE", 774},    {"Zubin Mathew", "EEE", 768},
        {"Advait Nayak", "CSE", 980},   {"Chirag Menon", "ISE", 920},  {"Farhan Ali", "ECE", 870},
        {"Gautam Iyer", "ME", 810},     {"Harsh Vaidya", "EEE", 740},  {"Lohit Prasad", "CV", 690}};
    /* A101 = 0, B201 = 10, C301 = 20. Several pairs want the same rooms on purpose. */
    static const int CH[5][3] = {{0, 10, 20}, {0, 1, 10}, {10, 0, 2}, {20, 21, 10}, {0, 10, 20}};
    char usn[16];
    long long now = (long long)time(NULL);
    memset(&db, 0, sizeof db);
    memcpy(db.magic, "HOSTEL1", 8);
    db.size = (int)sizeof db;
    for (int i = 0; i < 20; i++) {
        snprintf(usn, sizeof usn, "1RV25%s9%02d", S[i].branch, i + 1);
        add_student(usn, S[i].name, S[i].branch, S[i].cgpa, "student123");
    }
    for (int w = 0; w < 3; w++)
        for (int n = 1; n <= 10; n++) {
            Room r = {(char)('A' + w), (w + 1) * 100 + n};
            db.rooms[db.nrooms++] = r;
        }
    for (int i = 0; i < 7; i++) {
        Pair *p = &db.pairs[create_pair(2 * i, 2 * i + 1, 0)];
        if (i == 6) continue;                          /* the last pair has not chosen rooms */
        memcpy(p->choice, CH[i % 5], sizeof p->choice);
        p->proposed_by = p->a;
        p->confirmed = i != 5;                         /* one pair is waiting for the partner */
        if (p->confirmed) p->submitted = now - 3600 * (6 - i);
    }
    db.edge[8][9] = EDGE_DISSOLVE;                     /* Arnav asked Dhruv to split up */
    db.edge[18][17] = EDGE_INVITE;                     /* Harsh invited Gautam */
    set_password(db.office_salt, db.office_digest, "admin123");
    db.deadline = now + 7 * 24 * 3600;
}

/* ======================================================================
 * Part 4: Student rules. Each function returns NULL or the reason it refused.
 * ====================================================================== */
static int applications_open(void) {
    return !db.closed && !db.allocated && (long long)time(NULL) < db.deadline;
}
#define NEED_OPEN() do { if (!applications_open()) return "Applications are closed."; } while (0)

/* Upper case, letters and digits only. 0 if it cannot be a USN. */
static int clean_usn(char out[16], const char *in) {
    int n = 0;
    for (; *in; in++) {
        if (*in == ' ') continue;
        if (!isalnum((unsigned char)*in) || n == 15) return 0;
        out[n++] = (char)toupper((unsigned char)*in);
    }
    out[n] = 0;
    return n >= 5;
}
static void clean_text(char *out, size_t cap, const char *in) {
    size_t n = 0;
    while (*in == ' ') in++;
    for (; *in && n < cap - 1; in++) if ((unsigned char)*in >= 32 && *in != 127) out[n++] = *in;
    if (((unsigned char)*in & 0xC0) == 0x80) {          /* never keep half a UTF-8 letter */
        while (n && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}
static int find_student(const char *text) {
    char usn[16];
    return clean_usn(usn, text) ? hash_find(usn) : NONE;
}
static const char *register_student(const char *usn_in, const char *name_in, const char *branch_in,
                                    int cgpa, const char *password) {
    char usn[16], name[48], branch[16];
    NEED_OPEN();
    if (!clean_usn(usn, usn_in)) return "Enter your USN: 5 to 15 letters and numbers.";
    clean_text(name, sizeof name, name_in);
    clean_text(branch, sizeof branch, branch_in);
    if (!name[0]) return "Enter your name.";
    if (!branch[0]) return "Enter your branch.";
    if (cgpa < 0 || cgpa > 1000) return "CGPA must be a number from 0 to 10.";
    if (strlen(password) < 6 || strlen(password) > 64) return "Use a password of 6 to 64 characters.";
    if (hash_find(usn) != NONE) return "That USN is already registered.";
    if (db.nstudents == MAX_STUDENTS) return "The hostel list is full (100 students).";
    add_student(usn, name, branch, cgpa, password);
    hash_insert(db.nstudents - 1);
    enqueue(&student_list, db.nstudents - 1);
    return NULL;
}
static int invited_by(int student) {                    /* who this student has asked, or NONE */
    for (int v = 0; v < db.nstudents; v++) if (db.edge[student][v] == EDGE_INVITE) return v;
    return NONE;
}
static const char *send_invite(int me, int other) {
    NEED_OPEN();
    if (other == NONE) return "No student has that USN.";
    if (me == other) return "You cannot invite yourself.";
    if (pair_of(me) != NONE) return "You already have a roommate.";
    if (pair_of(other) != NONE) return "That student already has a roommate.";
    if (db.edge[me][other] == EDGE_INVITE) return "You have already invited that student.";
    if (db.edge[other][me] == EDGE_INVITE) return "That student has already invited you. Accept the request instead.";
    if (invited_by(me) != NONE) return "Cancel your current request before inviting someone else.";
    db.edge[me][other] = EDGE_INVITE;
    return NULL;
}
static void clear_edges(int s) {
    for (int v = 0; v < db.nstudents; v++) db.edge[s][v] = db.edge[v][s] = EDGE_NONE;
}
static const char *accept_invite(int me, int other) {
    NEED_OPEN();
    if (other == NONE || db.edge[other][me] != EDGE_INVITE) return "That request is no longer there.";
    clear_edges(me);                                    /* every other request to either is void */
    clear_edges(other);
    create_pair(other, me, 0);
    return NULL;
}
/* Take back my own invitation, or reject theirs. */
static const char *drop_invite(int me, int other) {
    NEED_OPEN();
    if (other != NONE && db.edge[me][other] == EDGE_INVITE) db.edge[me][other] = EDGE_NONE;
    else if (other != NONE && db.edge[other][me] == EDGE_INVITE) db.edge[other][me] = EDGE_NONE;
    else return "That request is no longer there.";
    return NULL;
}
static const char *submit_choices(int me, const int choice[CHOICES]) {
    NEED_OPEN();
    int g = pair_of(me);
    if (g == NONE) return "Find a roommate first. Rooms are chosen by pairs.";
    for (int i = 0; i < CHOICES; i++) {
        if (choice[i] < 0 || choice[i] >= db.nrooms) return "Choose three rooms.";
        for (int j = 0; j < i; j++) if (choice[i] == choice[j]) return "Choose three different rooms.";
    }
    Pair *p = &db.pairs[g];
    memcpy(p->choice, choice, sizeof p->choice);
    p->proposed_by = me;
    p->confirmed = 0;
    p->submitted = 0;
    return NULL;
}
static const char *confirm_choices(int me) {
    NEED_OPEN();
    int g = pair_of(me);
    if (g == NONE || db.pairs[g].proposed_by == NONE) return "There are no room choices to confirm.";
    Pair *p = &db.pairs[g];
    if (p->confirmed) return "These choices are already confirmed.";
    if (p->proposed_by == me) return "Your roommate has to confirm these choices.";
    p->confirmed = 1;
    p->submitted = (long long)time(NULL);
    return NULL;
}
static const char *ask_dissolve(int me) {
    NEED_OPEN();
    int g = pair_of(me);
    if (g == NONE) return "You do not have a roommate.";
    int other = partner_of(g, me);
    if (db.edge[me][other] || db.edge[other][me]) return "There is already a request to separate.";
    db.edge[me][other] = EDGE_DISSOLVE;
    return NULL;
}
static const char *answer_dissolve(int me, int agree) {
    NEED_OPEN();
    int g = pair_of(me);
    int other = g == NONE ? NONE : partner_of(g, me);
    if (g == NONE || (!db.edge[me][other] && !db.edge[other][me])) return "There is no request to separate.";
    if (agree) {
        if (db.edge[other][me] != EDGE_DISSOLVE) return "Your roommate has to agree.";
        db.pairs[g].active = 0;
    }
    db.edge[me][other] = db.edge[other][me] = EDGE_NONE;
    return NULL;
}

/* ======================================================================
 * Part 5: Allocation (Appendix A of the report)
 * ====================================================================== */
/* Highest CGPA first; equal CGPAs keep index order. O(U^2). */
static int sorted_unpaired(int out[MAX_STUDENTS]) {
    int n = 0;
    for (int s = 0; s < db.nstudents; s++) {
        if (pair_of(s) != NONE) continue;
        int i = n++;
        while (i > 0 && db.students[out[i - 1]].cgpa < db.students[s].cgpa) { out[i] = out[i - 1]; i--; }
        out[i] = s;
    }
    return n;
}
static void take_room(int g, int room, int via, int occupied[]) {
    db.pairs[g].room = room;
    db.pairs[g].via = via;
    occupied[room] = 1;
}
static const char *run_allocation(void) {
    int unpaired[MAX_STUDENTS], occupied[MAX_ROOMS] = {0}, pending[MAX_PAIRS], npending = 0;
    long long now = (long long)time(NULL);
    Heap heap = {{0}, 0};

    if (db.allocated) return "Rooms are already allocated. Undo first to run it again.";
    if (applications_open()) return "Close applications first, or wait for the deadline.";    /* step 1 */
    if (!db.nstudents) return "There are no students.";
    if (!db.nrooms) return "There are no rooms.";
    push_snapshot();                                                                            /* 2 */

    memset(db.edge, 0, sizeof db.edge);                 /* unanswered requests end here */
    int n = sorted_unpaired(unpaired);                                                          /* 3, 4 */
    for (int lo = 0, hi = n - 1; lo <= hi; lo++, hi--)                                          /* 5 */
        create_pair(unpaired[lo], unpaired[hi], 1);     /* lo == hi makes a singleton */

    for (int g = 0; g < MAX_PAIRS; g++) {                                                       /* 6 */
        Pair *p = &db.pairs[g];
        if (!p->active) continue;
        if (!p->confirmed) p->submitted = now;          /* no confirmed choices: last in a tie */
        heap_push(&heap, g);
    }
    for (int rank = 1; heap.size; rank++) {                                                     /* 7 */
        int g = heap_pop(&heap);
        Pair *p = &db.pairs[g];
        p->rank = rank;
        for (int c = 0; p->confirmed && c < CHOICES && p->room == NONE; c++)
            if (!occupied[p->choice[c]]) take_room(g, p->choice[c], c + 1, occupied);
        if (p->room == NONE) pending[npending++] = g;
    }
    empty_queue(&waitlist);
    for (int i = 0; i < npending; i++) {                                                        /* 8 */
        int r = 0;
        while (r < db.nrooms && occupied[r]) r++;
        if (r < db.nrooms) take_room(pending[i], r, VIA_FALLBACK, occupied);
        else {                                                                                  /* 9 */
            enqueue(&waitlist, pending[i]);
            db.pairs[pending[i]].waiting = waitlist.size;
            db.pairs[pending[i]].via = VIA_WAITLIST;
        }
    }
    db.allocated = 1;
    return NULL;                                        /* 10: the caller saves */
}
static const char *undo_allocation(void) {
    if (!db.allocated) return "There is no allocation to undo.";
    if (!pop_snapshot()) {
        /* Snapshots live in memory only. After a restart, take the results off instead. */
        for (int g = 0; g < MAX_PAIRS; g++) {
            Pair *p = &db.pairs[g];
            if (p->generated) p->active = p->generated = 0;
            if (!p->confirmed) p->submitted = 0;
            p->room = NONE;
            p->waiting = p->rank = p->via = 0;
        }
        db.allocated = 0;
    }
    db.closed = 1;                  /* stay closed, so allocation can run again at once */
    rebuild_indexes();
    return NULL;
}

/* ======================================================================
 * Part 6: Office rules
 * ====================================================================== */
#define NEED_NO_RESULTS() do { if (db.allocated) return "Undo the allocation first."; } while (0)

static const char *set_deadline(long long when) {
    NEED_NO_RESULTS();
    if (when <= (long long)time(NULL)) return "Choose a date in the future, or close applications now.";
    if (when > (long long)time(NULL) + 366LL * 24 * 3600) return "Choose a date within a year.";
    db.deadline = when;
    db.closed = 0;
    return NULL;
}
static const char *close_applications(void) {
    NEED_OPEN();
    db.closed = 1;
    return NULL;
}
static int find_room(char wing, int number) {
    for (Node *n = room_list.front; n; n = n->next)
        if (db.rooms[n->index].wing == wing && db.rooms[n->index].number == number) return n->index;
    return NONE;
}
static int room_from_name(const char *s) {              /* "A101" */
    char *end;
    long number = isalpha((unsigned char)s[0]) ? strtol(s + 1, &end, 10) : 0;
    return number < 1 || number > 9999 || *end ? NONE : find_room((char)toupper((unsigned char)s[0]), (int)number);
}
static const char *add_room(const char *name) {
    NEED_NO_RESULTS();
    char *end, wing = (char)toupper((unsigned char)name[0]);
    long number = isalpha((unsigned char)wing) ? strtol(name + 1, &end, 10) : 0;
    if (number < 100 || number > 999 || *end) return "Name the room like A111: one letter and three digits.";
    if (find_room(wing, (int)number) != NONE) return "That room already exists.";
    if (db.nrooms == MAX_ROOMS) return "The room list is full (100 rooms).";
    int at = db.nrooms;                                 /* keep wing and number order */
    while (at > 0 && (db.rooms[at - 1].wing > wing ||
           (db.rooms[at - 1].wing == wing && db.rooms[at - 1].number > number))) {
        db.rooms[at] = db.rooms[at - 1];
        at--;
    }
    db.rooms[at].wing = wing;
    db.rooms[at].number = (int)number;
    db.nrooms++;
    for (int g = 0; g < MAX_PAIRS; g++)                 /* rooms after it moved up by one */
        for (int c = 0; c < CHOICES; c++) if (db.pairs[g].choice[c] >= at) db.pairs[g].choice[c]++;
    rebuild_indexes();
    return NULL;
}
static const char *remove_room(int r) {
    NEED_NO_RESULTS();
    if (r == NONE) return "There is no such room.";
    for (int i = r; i < db.nrooms - 1; i++) db.rooms[i] = db.rooms[i + 1];
    db.nrooms--;
    for (int g = 0; g < MAX_PAIRS; g++) {
        Pair *p = &db.pairs[g];
        int lost = 0;
        for (int c = 0; c < CHOICES; c++) {
            if (p->choice[c] == r) lost = 1;
            else if (p->choice[c] > r) p->choice[c]--;
        }
        if (!lost) continue;                            /* this pair has to choose again */
        for (int c = 0; c < CHOICES; c++) p->choice[c] = NONE;
        p->proposed_by = NONE;
        p->confirmed = 0;
        p->submitted = 0;
    }
    rebuild_indexes();
    return NULL;
}

/* ======================================================================
 * Part 7: Web server
 * ====================================================================== */

/* ---------- Growing text buffer ---------- */
typedef struct { char *s; size_t len, cap; } Buf;
static void buf_add(Buf *b, const char *data, size_t n) {
    if (b->len + n + 1 > b->cap) {
        while (b->cap < b->len + n + 1) b->cap = b->cap ? b->cap * 2 : 1024;
        b->s = realloc(b->s, b->cap);
        if (!b->s) { fprintf(stderr, "Out of memory\n"); exit(1); }
    }
    memcpy(b->s + b->len, data, n);
    b->s[b->len += n] = 0;
}
static void put(Buf *b, const char *fmt, ...) {
    char text[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof text) n = sizeof text - 1;
    if (n > 0) buf_add(b, text, (size_t)n);
}
static void put_string(Buf *b, const char *t) {         /* a quoted JSON string */
    put(b, "\"");
    for (; *t; t++) {
        if (*t == '"' || *t == '\\') put(b, "\\%c", *t);
        else if ((unsigned char)*t < 32) put(b, "\\u%04x", *t);
        else buf_add(b, t, 1);
    }
    put(b, "\"");
}
static void put_csv(Buf *b, const char *t) {
    put(b, "\"");
    if (*t && strchr("=+-@\t\r", *t)) put(b, "'");      /* spreadsheets must not run it as a formula */
    for (; *t; t++) { if (*t == '"') put(b, "\""); buf_add(b, t, 1); }
    put(b, "\"");
}

/* ---------- Requests, responses and sessions ---------- */
typedef struct {
    char method[8], path[128], query[256], cookie[256], host[64];
    int from_page;
    char *body;
} Request;
typedef struct { int status; const char *type, *extra; char cookie[128]; Buf body; } Response;

enum { GUEST = -2, OFFICE = -1 };                       /* 0 and up: a student */
#define SESSIONS 64
#define SESSION_SECONDS (2 * 3600)
static struct { char token[33]; int who; time_t expires; } session[SESSIONS];

static int find_session(const Request *q) {
    const char *t = strstr(q->cookie, "hostel_sid=");
    if (!t || strlen(t + 11) < 32) return NONE;
    for (int i = 0; i < SESSIONS; i++)
        if (session[i].token[0] && session[i].expires > time(NULL) && !strncmp(session[i].token, t + 11, 32)) return i;
    return NONE;
}
static void start_session(Response *r, int who) {
    static int next;
    unsigned char raw[16];
    int i = next++ % SESSIONS;
    if (!random_bytes(raw, 16)) exit(1);
    for (int k = 0; k < 16; k++) snprintf(session[i].token + 2 * k, 3, "%02x", raw[k]);
    session[i].who = who;
    session[i].expires = time(NULL) + SESSION_SECONDS;
    snprintf(r->cookie, sizeof r->cookie, "hostel_sid=%s; Path=/; HttpOnly; SameSite=Strict", session[i].token);
}

/* ---------- JSON ---------- */
static void put_room_name(Buf *b, int r) {
    if (r == NONE) put(b, "null"); else put(b, "\"%c%d\"", db.rooms[r].wing, db.rooms[r].number);
}
static void put_person(Buf *b, int s) {                 /* left open for more fields */
    put(b, "{\"usn\":\"%s\",\"name\":", db.students[s].usn);
    put_string(b, db.students[s].name);
    put(b, ",\"branch\":");
    put_string(b, db.students[s].branch);
}
static void put_group(Buf *b, int g) {                  /* left open for more fields */
    const Pair *p = &db.pairs[g];
    put(b, "{\"id\":%d,\"sum\":%d,\"type\":\"%s\",\"confirmed\":%d,\"rank\":%d,\"via\":%d,\"waiting\":%d,\"room\":",
        g + 1, cgpa_sum(g), p->a == p->b ? "single" : p->generated ? "auto" : "mutual", p->confirmed, p->rank, p->via, p->waiting);
    put_room_name(b, p->room);
    put(b, ",\"choices\":[");
    for (int c = 0; c < CHOICES && p->proposed_by != NONE; c++) { if (c) put(b, ","); put_room_name(b, p->choice[c]); }
    put(b, "],\"names\":[");
    put_string(b, db.students[p->a].name);
    if (p->a != p->b) { put(b, ","); put_string(b, db.students[p->b].name); }
    put(b, "]");
}
static void put_me(Buf *b, int me) {
    const char *comma = "";
    put(b, ",\"me\":");
    put_person(b, me);
    put(b, ",\"cgpa\":%d},\"sent\":", db.students[me].cgpa);
    int sent = invited_by(me), g = pair_of(me);
    if (sent == NONE) put(b, "null"); else { put_person(b, sent); put(b, "}"); }
    put(b, ",\"received\":[");
    for (int u = 0; u < db.nstudents; u++) {
        if (db.edge[u][me] != EDGE_INVITE) continue;
        put(b, "%s", comma);
        put_person(b, u);
        put(b, "}");
        comma = ",";
    }
    put(b, "]");
    if (g == NONE) return;
    const Pair *p = &db.pairs[g];
    int other = partner_of(g, me);
    put(b, ",\"group\":");
    put_group(b, g);
    put(b, "},\"mine\":%d,\"split\":\"%s\"", p->proposed_by == me,
        db.edge[me][other] == EDGE_DISSOLVE ? "asked" : db.edge[other][me] == EDGE_DISSOLVE ? "answer" : "");
    if (other != me) { put(b, ",\"partner\":"); put_person(b, other); put(b, "}"); }
}
static void put_office(Buf *b) {
    const char *comma = "";
    put(b, ",\"undo\":%d,\"students\":[", undo_depth);
    for (Node *n = student_list.front; n; n = n->next) {
        int g = pair_of(n->index);
        put(b, "%s", n == student_list.front ? "" : ",");
        put_person(b, n->index);
        put(b, ",\"cgpa\":%d,\"group\":%d}", db.students[n->index].cgpa, g + 1);
    }
    put(b, "],\"groups\":[");
    for (int g = 0; g < MAX_PAIRS; g++) {
        if (!db.pairs[g].active) continue;
        put(b, "%s", comma);
        put_group(b, g);
        put(b, "}");
        comma = ",";
    }
    put(b, "]");
}
static void state_json(Buf *b, int who) {
    int holder[MAX_ROOMS], demand[MAX_ROOMS] = {0};
    for (int r = 0; r < MAX_ROOMS; r++) holder[r] = NONE;
    for (int g = 0; g < MAX_PAIRS; g++) {
        const Pair *p = &db.pairs[g];
        if (!p->active) continue;
        if (p->room != NONE) holder[p->room] = g;
        for (int c = 0; c < CHOICES && p->confirmed; c++) demand[p->choice[c]]++;
    }
    put(b, "{\"role\":\"%s\",\"open\":%d,\"closed\":%d,\"allocated\":%d,\"deadline\":%lld,\"total\":%d,\"rooms\":[",
        who == GUEST ? "guest" : who == OFFICE ? "office" : "student", applications_open(), db.closed, db.allocated, db.deadline, db.nstudents);
    for (Node *n = room_list.front; n; n = n->next) {
        int r = n->index, g = holder[r];
        if (n != room_list.front) put(b, ",");
        put(b, "{\"name\":");
        put_room_name(b, r);
        put(b, ",\"wing\":\"%c\",\"floor\":%d,\"demand\":%d,\"beds\":%d,\"who\":[", db.rooms[r].wing, db.rooms[r].number / 100,
            demand[r], g == NONE ? 0 : db.pairs[g].a == db.pairs[g].b ? 1 : 2);
        if (g != NONE && who != GUEST) {
            put_string(b, db.students[db.pairs[g].a].name);
            if (db.pairs[g].a != db.pairs[g].b) { put(b, ","); put_string(b, db.students[db.pairs[g].b].name); }
        }
        put(b, "]}");
    }
    put(b, "]");
    if (who >= 0) put_me(b, who);
    if (who == OFFICE) put_office(b);
    put(b, "}");
}
/* Walks the student list; an exact USN comes straight from the hash table. */
static void search_json(Buf *b, const char *text, int me) {
    int exact = find_student(text), shown = 0;
    size_t len = strlen(text);
    put(b, "[");
    for (Node *n = student_list.front; n && len && shown < 8; n = n->next) {
        const Student *s = &db.students[n->index];
        const char *fields[2] = {s->name, s->usn};
        int hit = exact == n->index;
        for (int f = 0; f < 2 && !hit && exact == NONE; f++)
            for (const char *p = fields[f]; *p && !hit; p++) {
                size_t i = 0;
                while (i < len && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)text[i])) i++;
                hit = i == len;
            }
        if (!hit || n->index == me) continue;
        put(b, "%s", shown++ ? "," : "");
        put_person(b, n->index);
        put(b, ",\"taken\":%d}", pair_of(n->index) != NONE);
    }
    put(b, "]");
}
/* What the data structures hold at this moment, for the office page. */
static void structures_json(Buf *b) {
    int list[MAX_STUDENTS], n = sorted_unpaired(list), first = 1;
    Heap heap = {{0}, 0};
    put(b, "{\"hash\":[");
    for (int i = 0; i < HASH_SLOTS; i++) {
        if (hash_slot[i] == NONE) continue;
        const char *usn = db.students[hash_slot[i]].usn;
        put(b, "%s{\"slot\":%d,\"home\":%d,\"usn\":\"%s\"}", first ? "" : ",", i, hash_home(usn), usn);
        first = 0;
    }
    put(b, "],\"names\":[");
    for (int s = 0; s < db.nstudents; s++) { if (s) put(b, ","); put_string(b, db.students[s].name); }
    put(b, "],\"edges\":[");
    first = 1;
    for (int u = 0; u < db.nstudents; u++)
        for (int v = 0; v < db.nstudents; v++) {
            if (!db.edge[u][v]) continue;
            put(b, "%s[%d,%d,%d]", first ? "" : ",", u, v, db.edge[u][v]);
            first = 0;
        }
    put(b, "],\"unpaired\":[");
    for (int i = 0; i < n; i++) put(b, "%s{\"s\":%d,\"cgpa\":%d}", i ? "," : "", list[i], db.students[list[i]].cgpa);
    put(b, "],\"heap\":[");
    for (int g = 0; g < MAX_PAIRS; g++) if (db.pairs[g].active) heap_push(&heap, g);
    for (int i = 0; i < heap.size; i++)
        put(b, "%s{\"id\":%d,\"sum\":%d}", i ? "," : "", heap.item[i] + 1, cgpa_sum(heap.item[i]));
    put(b, "],\"queue\":[");
    for (Node *q = waitlist.front; q; q = q->next) put(b, "%s%d", q == waitlist.front ? "" : ",", q->index + 1);
    put(b, "],\"stack\":%d,\"snapshot\":%d}", undo_depth, (int)sizeof(Database));
}
static void export_csv(Buf *b) {
    char text[32];
    put(b, "\xEF\xBB\xBFUSN,Name,Branch,CGPA,Group,Roommate,Average CGPA,Room,Floor,Status,Waiting position,Group type\r\n");
    for (Node *n = student_list.front; n; n = n->next) {
        const Student *s = &db.students[n->index];
        int g = pair_of(n->index), other = g == NONE ? n->index : partner_of(g, n->index);
        const Pair *p = g == NONE ? NULL : &db.pairs[g];
        put_csv(b, s->usn); put(b, ",");
        put_csv(b, s->name); put(b, ",");
        put_csv(b, s->branch);
        put(b, ",%d.%02d,", s->cgpa / 100, s->cgpa % 100);
        if (p) put(b, "%d", g + 1);
        put(b, ",");
        put_csv(b, other == n->index ? "" : db.students[other].name);
        put(b, ",");
        if (p) put(b, "%.2f", cgpa_sum(g) / 200.0);
        text[0] = 0;
        if (p && p->room != NONE) snprintf(text, sizeof text, "%c%d", db.rooms[p->room].wing, db.rooms[p->room].number);
        put(b, ",");
        put_csv(b, text);
        put(b, ",");
        if (p && p->room != NONE) put(b, "%d", db.rooms[p->room].number / 100);
        put(b, ",%s,", !p ? "Unpaired" : p->room != NONE ? "Allocated" : p->waiting ? "Waiting" : "Not allocated yet");
        if (p && p->waiting) put(b, "%d", p->waiting);
        put(b, ",%s\r\n", !p ? "" : p->a == p->b ? "Singleton" : p->generated ? "Automatic" : "Mutual");
    }
}

/* ---------- Form fields ---------- */
static int hex_value(char c) {
    return c >= '0' && c <= '9' ? c - '0' : isxdigit((unsigned char)c) ? tolower((unsigned char)c) - 'a' + 10 : -1;
}
static void form_field(const char *form, const char *key, char *out, size_t cap) {
    size_t k = strlen(key), n = 0;
    out[0] = 0;
    for (const char *p = form; p && *p; p = strchr(p, '&'), p = p ? p + 1 : p) {
        if (strncmp(p, key, k) || p[k] != '=') continue;
        for (p += k + 1; *p && *p != '&' && n < cap - 1; p++) {
            int c = *p == '+' ? ' ' : (unsigned char)*p;
            if (c == '%' && hex_value(p[1]) >= 0 && hex_value(p[2]) >= 0) {
                c = hex_value(p[1]) * 16 + hex_value(p[2]);
                p += 2;
            }
            if (c) out[n++] = (char)c;
        }
        out[n] = 0;
        return;
    }
}
static int parse_cgpa(const char *s) {                  /* "9.13" -> 913, or -1 */
    char *end;
    double v = isdigit((unsigned char)s[0]) ? strtod(s, &end) : -1;
    return !(v >= 0 && v <= 10) || *end ? -1 : (int)(v * 100 + 0.5);
}

/* ---------- Routes ---------- */
static void fail(Response *r, int status, const char *why) {
    r->status = status;
    r->body.len = 0;
    put(&r->body, "{\"error\":");
    put_string(&r->body, why);
    put(&r->body, "}");
}
static void get_api(const char *path, const Request *q, Response *r, int who) {
    char text[64];
    if (!strcmp(path, "state")) state_json(&r->body, who);
    else if (who == GUEST) fail(r, 401, "Log in first.");
    else if (!strcmp(path, "search")) {
        form_field(q->query, "q", text, sizeof text);
        search_json(&r->body, text, who);
    } else if (who == OFFICE && !strcmp(path, "structures")) structures_json(&r->body);
    else if (who == OFFICE && !strcmp(path, "export.csv")) {
        export_csv(&r->body);
        r->type = "text/csv; charset=utf-8";
        r->extra = "Content-Disposition: attachment; filename=\"hostel-allocation.csv\"\r\n";
    } else fail(r, 404, "Not found.");
}
static void post_api(const char *path, const Request *q, Response *r, int who) {
    char usn[32], name[128], branch[64], password[128], text[128];
    const char *f = q->body, *error = NULL;
    form_field(f, "usn", usn, sizeof usn);
    form_field(f, "password", password, sizeof password);
    int other = find_student(usn), sid = find_session(q);

    if (!strcmp(path, "register")) {
        form_field(f, "name", name, sizeof name);
        form_field(f, "branch", branch, sizeof branch);
        form_field(f, "cgpa", text, sizeof text);
        error = register_student(usn, name, branch, parse_cgpa(text), password);
        if (!error) start_session(r, db.nstudents - 1);
    } else if (!strcmp(path, "login")) {
        if (other == NONE || !password_matches(db.students[other].salt, db.students[other].digest, password))
            error = "That USN and password do not match.";
        else start_session(r, other);
    } else if (!strcmp(path, "office/login")) {
        if (!password_matches(db.office_salt, db.office_digest, password)) error = "That is not the office password.";
        else start_session(r, OFFICE);
    } else if (!strcmp(path, "logout")) {
        if (sid != NONE) session[sid].token[0] = 0;
    } else if (who == GUEST) error = "Log in first.";
    else if (who >= 0) {
        if (!strcmp(path, "invite")) error = send_invite(who, other);
        else if (!strcmp(path, "accept")) error = accept_invite(who, other);
        else if (!strcmp(path, "drop")) error = drop_invite(who, other);
        else if (!strcmp(path, "choices")) {
            int c[CHOICES];
            for (int i = 0; i < CHOICES; i++) {
                char key[3] = {'c', (char)('1' + i), 0};
                form_field(f, key, text, sizeof text);
                c[i] = room_from_name(text);
            }
            error = submit_choices(who, c);
        } else if (!strcmp(path, "confirm")) error = confirm_choices(who);
        else if (!strcmp(path, "split")) error = ask_dissolve(who);
        else if (!strcmp(path, "split/agree")) error = answer_dissolve(who, 1);
        else if (!strcmp(path, "split/cancel")) error = answer_dissolve(who, 0);
        else error = "Not found.";
    } else {
        form_field(f, "value", text, sizeof text);
        if (!strcmp(path, "office/deadline")) error = set_deadline(atoll(text));
        else if (!strcmp(path, "office/close")) error = close_applications();
        else if (!strcmp(path, "office/allocate")) error = run_allocation();
        else if (!strcmp(path, "office/undo")) error = undo_allocation();
        else if (!strcmp(path, "office/add-room")) error = add_room(text);
        else if (!strcmp(path, "office/remove-room")) error = remove_room(room_from_name(text));
        else if (!strcmp(path, "office/reset")) {
            while (undo_top) pop_snapshot();
            seed_database();
            rebuild_indexes();
            for (int i = 0; i < SESSIONS; i++) if (session[i].who != OFFICE) session[i].token[0] = 0;
        } else error = "Not found.";
    }
    if (error) { fail(r, 400, error); return; }
    if (!save_database()) { fail(r, 500, "The change could not be saved to the data folder."); return; }
    put(&r->body, "{}");
}
static void send_file(const char *path, Response *r) {
    static const char *types[][2] = {{".html", "text/html; charset=utf-8"}, {".css", "text/css; charset=utf-8"},
        {".js", "text/javascript; charset=utf-8"}, {".jpg", "image/jpeg"}, {".svg", "image/svg+xml"}, {".woff2", "font/woff2"}};
    char file[160], part[8192];
    size_t n, ok = 1;
    if (!strcmp(path, "/")) path = "/index.html";
    for (const char *p = path; *p; p++)                 /* no "..", no other folders */
        if (!(islower((unsigned char)*p) || isdigit((unsigned char)*p) || strchr("/-.", *p)) || (p[0] == '.' && p[1] == '.')) ok = 0;
    const char *ext = strrchr(path, '.');
    r->type = NULL;
    for (size_t i = 0; ext && i < sizeof types / sizeof *types; i++) if (!strcmp(ext, types[i][0])) r->type = types[i][1];
    snprintf(file, sizeof file, "web%s", path);
    FILE *f = ok && r->type ? fopen(file, "rb") : NULL;
    if (!f) { r->status = 404; r->type = "text/plain"; put(&r->body, "Not found"); return; }
    while ((n = fread(part, 1, sizeof part, f)) > 0) buf_add(&r->body, part, n);
    fclose(f);
    if (ext && (!strcmp(ext, ".jpg") || !strcmp(ext, ".woff2"))) r->extra = "Cache-Control: max-age=3600\r\n";
}
static void handle(const Request *q, Response *r) {
    int post = !strcmp(q->method, "POST"), get = !strcmp(q->method, "GET");
    r->status = 200;
    r->type = "application/json; charset=utf-8";
    if (!post && !get) { fail(r, 405, "Method not allowed."); return; }
    if (strncmp(q->path, "/api/", 5)) { if (get) send_file(q->path, r); else fail(r, 404, "Not found."); return; }
    /* Another website open in the same browser must not be able to use this API. */
    if ((strncmp(q->host, "127.0.0.1:", 10) && strncmp(q->host, "localhost:", 10)) || (post && !q->from_page)) {
        fail(r, 403, "Open this site from its own address.");
        return;
    }
    int sid = find_session(q), who = sid == NONE ? GUEST : session[sid].who;
    if (sid != NONE) session[sid].expires = time(NULL) + SESSION_SECONDS;
    if (post) post_api(q->path + 5, q, r, who); else get_api(q->path + 5, q, r, who);
}

/* ---------- Sockets ----------
 * Requests are answered one at a time. select() only waits for whichever
 * connection has data, because browsers open spare ones that stay silent. */
#define MAX_CLIENTS 60
#define MAX_REQUEST 16384
typedef struct { Socket fd; char *buf; int len; time_t since; } Client;
static Client client[MAX_CLIENTS];
static int nclients;

static void read_header(const char *head, const char *name, char *out, size_t cap) {
    size_t n = strlen(name), i;
    out[0] = 0;
    for (const char *p = strstr(head, "\r\n"); p; p = strstr(p, "\r\n")) {
        p += 2;
        for (i = 0; i < n && tolower((unsigned char)p[i]) == name[i]; i++) {}
        if (i < n || p[n] != ':') continue;
        for (p += n + 1; *p == ' '; p++) {}
        for (i = 0; i < cap - 1 && p[i] && p[i] != '\r'; i++) out[i] = p[i];
        out[i] = 0;
        return;
    }
}
static void send_all(Socket fd, const char *s, size_t n) {
    while (n) {
        int k = (int)send(fd, s, n > 65536 ? 65536 : (int)n, 0);
        if (k <= 0) return;
        s += k;
        n -= (size_t)k;
    }
}
static void send_response(Socket fd, Response *r) {
    Buf h = {0};
    put(&h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n", r->status,
        r->status == 200 ? "OK" : "Error", r->type ? r->type : "text/plain", (unsigned long)r->body.len);
    put(&h, "X-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'self'; "
            "style-src 'self' 'unsafe-inline'; img-src 'self' data:; frame-ancestors 'none'\r\n%s",
        r->extra ? r->extra : "Cache-Control: no-store\r\n");
    if (r->cookie[0]) put(&h, "Set-Cookie: %s\r\n", r->cookie);
    put(&h, "\r\n");
    send_all(fd, h.s, h.len);
    if (r->body.len) send_all(fd, r->body.s, r->body.len);
    free(h.s);
    free(r->body.s);
}
/* 1 = answered, 0 = the request has not fully arrived yet */
static int serve(Client *c) {
    Request q;
    Response r;
    char text[24], url[400];
    memset(&q, 0, sizeof q);
    memset(&r, 0, sizeof r);
    char *end = strstr(c->buf, "\r\n\r\n");
    if (!end && c->len < MAX_REQUEST) return 0;
    long need = 0;
    int space = end ? MAX_REQUEST - (int)(end + 4 - c->buf) : 0;
    if (end) {
        end[2] = 0;
        read_header(c->buf, "content-length", text, sizeof text);
        need = strtol(text, NULL, 10);
    }
    if (!end || need < 0 || need > space) { r.type = "application/json"; fail(&r, 413, "Request too large."); send_response(c->fd, &r); return 1; }
    if (c->len - (int)(end + 4 - c->buf) < need) { end[2] = '\r'; return 0; }
    q.body = end + 4;
    q.body[need] = 0;
    read_header(c->buf, "cookie", q.cookie, sizeof q.cookie);
    read_header(c->buf, "host", q.host, sizeof q.host);
    read_header(c->buf, "x-smart-hostel", text, sizeof text);
    q.from_page = text[0] == '1';
    if (sscanf(c->buf, "%7s %399s", q.method, url) != 2) fail(&r, 400, "Bad request.");
    else {
        char *mark = strchr(url, '?');
        if (mark) { *mark++ = 0; snprintf(q.query, sizeof q.query, "%.255s", mark); }
        snprintf(q.path, sizeof q.path, "%.127s", url);
        handle(&q, &r);
    }
    send_response(c->fd, &r);
    return 1;
}
static void drop_client(int i) {
    close_socket(client[i].fd);
    free(client[i].buf);
    client[i] = client[--nclients];
}
static Socket open_port(int *port) {
#ifdef _WIN32
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return INVALID_SOCKET;
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    for (int last = *port + 10; *port < last; ++*port) {
        struct sockaddr_in a;
        int yes = 1;
        Socket s = socket(AF_INET, SOCK_STREAM, 0);
        if (s == INVALID_SOCKET) return s;
#ifdef _WIN32
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char *)&yes, sizeof yes);
#else
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons((unsigned short)*port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);     /* this computer only */
        if (!bind(s, (struct sockaddr *)&a, sizeof a) && !listen(s, 32)) return s;
        close_socket(s);
    }
    return INVALID_SOCKET;
}
static void serve_forever(Socket listener) {
    for (;;) {
        fd_set ready;
        struct timeval wait = {5, 0};
        Socket max = listener;
        FD_ZERO(&ready);
        if (nclients < MAX_CLIENTS) FD_SET(listener, &ready);
        for (int i = 0; i < nclients; i++) {
            FD_SET(client[i].fd, &ready);
            if (client[i].fd > max) max = client[i].fd;
        }
        int n = select((int)max + 1, &ready, NULL, NULL, &wait);
        for (int i = nclients - 1; i >= 0; i--) {       /* backwards: drop_client moves the last one */
            Client *c = &client[i];
            if (n > 0 && FD_ISSET(c->fd, &ready)) {
                int k = (int)recv(c->fd, c->buf + c->len, MAX_REQUEST - c->len, 0);
                if (k <= 0) { drop_client(i); continue; }
                c->buf[c->len += k] = 0;
                if (serve(c)) drop_client(i);
            } else if (time(NULL) - c->since > 15) drop_client(i);
        }
        if (n > 0 && nclients < MAX_CLIENTS && FD_ISSET(listener, &ready)) {
            Socket fd = accept(listener, NULL, NULL);
            if (fd == INVALID_SOCKET) continue;
#ifdef _WIN32
            DWORD limit = 5000;
#else
            struct timeval limit = {5, 0};
#endif
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (char *)&limit, sizeof limit);
            client[nclients].fd = fd;
            client[nclients].len = 0;
            client[nclients].since = time(NULL);
            client[nclients++].buf = allocate_memory(MAX_REQUEST + 1);
        }
    }
}

#ifndef TESTING
int main(int argc, char **argv) {
    int port = 8080, open_browser = 0;
    char dir[1024], command[128];
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--open")) open_browser = 1;
        else if (atoi(argv[i]) > 0) port = atoi(argv[i]);
    }
    /* Use the program's own folder, wherever it was started from. */
    snprintf(dir, sizeof dir, "%s", argv[0]);
    char *slash = strrchr(dir, '/'), *back = strrchr(dir, '\\');
    if (back > slash) slash = back;
    if (slash) { *slash = 0; if (change_dir(dir)) fprintf(stderr, "Could not enter %s\n", dir); }

    FILE *page = fopen("web/index.html", "rb");
    if (!page) { fprintf(stderr, "The web folder is missing. Keep it next to the program.\n"); return 1; }
    fclose(page);
    make_dir("data");
    int loaded = load_database();
    if (loaded < 0) {
        fprintf(stderr, "data/hostel.bin is damaged or from another version. It was left alone.\n"
                        "Rename it to start again with the sample data.\n");
        return 1;
    }
    if (!loaded) {
        seed_database();
        if (!save_database()) { fprintf(stderr, "Cannot write to the data folder.\n"); return 1; }
    }
    rebuild_indexes();
    Socket listener = open_port(&port);
    if (listener == INVALID_SOCKET) { fprintf(stderr, "Could not open a port.\n"); return 1; }
    printf("\n  Smart Hostel is running at  http://localhost:%d\n\n"
           "  Keep this window open. Press Ctrl+C to stop.\n\n", port);
    fflush(stdout);
    if (open_browser) {
#ifdef _WIN32
        snprintf(command, sizeof command, "start \"\" http://localhost:%d", port);
#elif defined(__APPLE__)
        snprintf(command, sizeof command, "open http://localhost:%d", port);
#else
        snprintf(command, sizeof command, "xdg-open http://localhost:%d >/dev/null 2>&1 &", port);
#endif
        if (system(command)) printf("  Open that address in your browser.\n");
    }
    serve_forever(listener);
    return 0;
}
#endif
