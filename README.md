# Smart Hostel

A hostel room allocation system built for our Data Structures lab. You pick a roommate, rank three rooms together, and the hostel office hands out rooms by CGPA.

The backend is one C file, `server.c`. It runs the website, saves the data and does the allocation using data structures written by hand. The pages are plain HTML, CSS and JavaScript.

![Home page](docs/home.png)

## Running it

**Windows:** click Code, then Download ZIP. Extract it and double-click `start.bat`. The site opens at http://localhost:8080. Keep the black window open while you use it.

Windows may warn you about an unknown program, because the exe isn't signed. Click More info, then Run anyway. If you'd rather compile it yourself, run `build.bat` (you need gcc).

**Linux or macOS:** run `./start.sh`.

## Try it out

It starts with 20 made-up students and 30 rooms.

| Who | Login | Password |
|---|---|---|
| Hostel office | none, only a password | `admin123` |
| Student | `1RV25ME918` (more under Students in the office) | `student123` |

1. Log in as `1RV25ME918` and accept Harsh's invitation. Tap the heart on three rooms and send them.
2. Open a private window, log in as `1RV25EEE919` and confirm the rooms.
3. In the hostel office, open **Data structures** to see the heap, hash table and request matrix.
4. Close applications and allocate the rooms. If you don't like the result, undo it.

To see the waiting list fill up, remove rooms in **Room map** until there are fewer rooms than groups.

## Which data structure does what

The numbers in brackets are sections of our project report.

| Part | Where in `server.c` |
|---|---|
| Hash table, 257 slots, linear probing | `hash_insert`, `hash_find` |
| Adjacency matrix, 1 invite, 2 dissolve | `db.edge`, `EDGE_INVITE`, `EDGE_DISSOLVE` |
| Max heap and priority rule (2.5) | `heap_push`, `heap_pop`, `goes_before` |
| FIFO queue and linked lists | `enqueue`, `dequeue`, `student_list`, `waitlist` |
| Snapshot stack for undo | `push_snapshot`, `pop_snapshot` |
| Insertion sort of unpaired students | `sorted_unpaired` |
| Allocation (Appendix A, steps numbered) | `run_allocation` |
| Mutual requests (3.2) | `send_invite`, `accept_invite` |
| Binary file (3.4) | `save_database`, `load_database` |
| CSV export (3.4) | `export_csv` |
| Validation checklist (Table 4.2) | `tests/test.c` |

Run the tests with `gcc -std=gnu99 tests/test.c -o test -lws2_32 -lbcrypt && test` on Windows, or `cc -std=gnu99 tests/test.c -o test && ./test` elsewhere.

## Things we added to the report's design

- Student registration.
- The office can add and remove rooms before allocation.
- Undo still works after a restart, when the snapshot is gone, by taking the results off again.
- If the number of students is odd, the one left alone is ranked by twice their own CGPA.

## Good to know

- Everything is saved in `data/hostel.bin`. Delete it to start again.
- Only this computer can open the site. It is a demonstration, not a production system.
- The pictures in `web/img` are drawings. Replace any `.jpg` with your own photo of the same name.

## Credits

The fonts Urbanist and Gilda Display are used under the SIL Open Font License.
