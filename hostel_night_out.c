/*
 * Hostel Night-Out Pass Register
 * PPS Hackathon · A.Y. 2026-27
 *
 * Features:
 *  1. Issue a night-out pass (student, roll no, place, date out, expected return)
 *  2. Mark student return (in-place file update using fseek())
 *  3. List students who are currently out
 *  4. Show monthly pass count per student
 *  5. View all issued passes
 *  6. Update an existing pass's place/expected return (in-place using fseek())
 */

 
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DATA_FILE "passes.dat"
#define NAME_LEN 50
#define ROLL_LEN 20
#define PLACE_LEN 50
#define DATE_LEN 12

typedef struct {
    int passId;
    char rollNo[ROLL_LEN];
    char studentName[NAME_LEN];
    char place[PLACE_LEN];
    char dateOut[DATE_LEN];        /* Format: DD-MM-YYYY */
    char expectedReturn[DATE_LEN]; /* Format: DD-MM-YYYY */
    char actualReturn[DATE_LEN];   /* Format: DD-MM-YYYY or "-" */
    int returned;                  /* 0 = Still Out, 1 = Returned */
} NightOutPass;

typedef struct {
    char rollNo[ROLL_LEN];
    char studentName[NAME_LEN];
    int count;
} StudentMonthlyCount;

/* --- Input & String Helpers --- */

static void trimSpaces(char *s) {
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] != '\0' && isspace((unsigned char)s[start])) {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, len - start + 1);
    }
}

static int readLine(const char *prompt, char *buf, size_t size) {
    if (prompt != NULL) {
        printf("%s", prompt);
    }
    if (fgets(buf, (int)size, stdin) == NULL) {
        return 0;
    }
    /* If input exceeded buffer, discard remainder of the line */
    if (strchr(buf, '\n') == NULL) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }
    trimSpaces(buf);
    return 1;
}

static int readNonEmptyLine(const char *prompt, char *buf, size_t size) {
    while (1) {
        if (!readLine(prompt, buf, size)) {
            return 0;
        }
        if (buf[0] != '\0') {
            return 1;
        }
        printf("  Input cannot be empty. Please try again.\n");
    }
}

static int readInt(const char *prompt, int *outVal) {
    char buf[64];
    char *endPtr;
    long val;
    while (1) {
        if (!readLine(prompt, buf, sizeof(buf))) {
            return 0;
        }
        if (buf[0] == '\0') {
            printf("  Please enter a valid number.\n");
            continue;
        }
        val = strtol(buf, &endPtr, 10);
        if (*endPtr == '\0') {
            *outVal = (int)val;
            return 1;
        }
        printf("  Invalid integer. Please try again.\n");
    }
}

static int strEqualsIgnoreCase(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == *b;
}

/* --- Date Helpers --- */

static int isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int daysInMonth(int month, int year) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return days[month - 1];
}

/*
 * Parses DD-MM-YYYY or DD/MM/YYYY, validates calendar date,
 * and writes normalized "DD-MM-YYYY" into outNormalized (if non-NULL).
 */
static int parseAndValidateDate(const char *input, int *dOut, int *mOut, int *yOut, char *outNormalized) {
    int d = 0, m = 0, y = 0;
    char sep1 = '\0', sep2 = '\0', extra = '\0';

    if (sscanf(input, "%d%c%d%c%d%c", &d, &sep1, &m, &sep2, &y, &extra) != 5) {
        return 0;
    }
    if ((sep1 != '-' && sep1 != '/') || sep1 != sep2) {
        return 0;
    }
    if (y < 2000 || y > 2100 || m < 1 || m > 12) {
        return 0;
    }
    if (d < 1 || d > daysInMonth(m, y)) {
        return 0;
    }

    if (dOut) *dOut = d;
    if (mOut) *mOut = m;
    if (yOut) *yOut = y;
    if (outNormalized) {
        snprintf(outNormalized, DATE_LEN, "%02d-%02d-%04d", d, m, y);
    }
    return 1;
}

static int compareDates(int d1, int m1, int y1, int d2, int m2, int y2) {
    if (y1 != y2) return (y1 < y2) ? -1 : 1;
    if (m1 != m2) return (m1 < m2) ? -1 : 1;
    if (d1 != d2) return (d1 < d2) ? -1 : 1;
    return 0;
}

static void readValidDate(const char *prompt, char *outDate, int *dOut, int *mOut, int *yOut) {
    char buf[32];
    while (1) {
        if (!readNonEmptyLine(prompt, buf, sizeof(buf))) {
            exit(0);
        }
        if (parseAndValidateDate(buf, dOut, mOut, yOut, outDate)) {
            return;
        }
        printf("  Invalid date. Please use DD-MM-YYYY format (e.g., 07-12-2026).\n");
    }
}

/* --- File Utility --- */

static int getNextPassId(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    if (fp == NULL) {
        return 1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return 1;
    }
    long size = ftell(fp);
    fclose(fp);
    if (size <= 0) {
        return 1;
    }
    return (int)(size / (long)sizeof(NightOutPass)) + 1;
}

static void printTableHeader(void) {
    printf("\n%-5s %-12s %-20s %-18s %-12s %-12s %-12s %-10s\n",
           "ID", "Roll No", "Student Name", "Place", "Date Out", "Exp Return", "Act Return", "Status");
    printf("-------------------------------------------------------------------------------------------------------------\n");
}

static void printPassRow(const NightOutPass *p) {
    printf("%-5d %-12.12s %-20.20s %-18.18s %-12s %-12s %-12s %-10s\n",
           p->passId,
           p->rollNo,
           p->studentName,
           p->place,
           p->dateOut,
           p->expectedReturn,
           p->actualReturn,
           p->returned ? "Returned" : "OUT");
}

/* --- Core Features --- */

static void issueNightOutPass(void) {
    NightOutPass pass;
    memset(&pass, 0, sizeof(pass));

    printf("\n=== Issue Night-Out Pass ===\n");
    pass.passId = getNextPassId();

    if (!readNonEmptyLine("Student Roll No / ID : ", pass.rollNo, sizeof(pass.rollNo))) return;
    if (!readNonEmptyLine("Student Name         : ", pass.studentName, sizeof(pass.studentName))) return;
    if (!readNonEmptyLine("Place Visiting       : ", pass.place, sizeof(pass.place))) return;

    int dOut, mOut, yOut;
    readValidDate("Date Out (DD-MM-YYYY): ", pass.dateOut, &dOut, &mOut, &yOut);

    int dRet, mRet, yRet;
    while (1) {
        readValidDate("Expected Return Date : ", pass.expectedReturn, &dRet, &mRet, &yRet);
        if (compareDates(dRet, mRet, yRet, dOut, mOut, yOut) >= 0) {
            break;
        }
        printf("  Return date cannot be earlier than Date Out (%s).\n", pass.dateOut);
    }

    snprintf(pass.actualReturn, sizeof(pass.actualReturn), "-");
    pass.returned = 0;

    FILE *fp = fopen(DATA_FILE, "ab");
    if (fp == NULL) {
        perror("Error opening pass register file");
        return;
    }

    if (fwrite(&pass, sizeof(NightOutPass), 1, fp) != 1) {
        perror("Error writing pass to file");
        fclose(fp);
        return;
    }

    fclose(fp);
    printf("\nPass #%d issued successfully for %s (%s).\n", pass.passId, pass.studentName, pass.rollNo);
}

static void listStudentsCurrentlyOut(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    if (fp == NULL) {
        printf("\nNo pass records found yet.\n");
        return;
    }

    NightOutPass pass;
    int count = 0;

    printf("\n=== Students Currently Out ===\n");
    while (fread(&pass, sizeof(NightOutPass), 1, fp) == 1) {
        if (!pass.returned) {
            if (count == 0) {
                printTableHeader();
            }
            printPassRow(&pass);
            count++;
        }
    }

    fclose(fp);

    if (count == 0) {
        printf("All students have returned to the hostel.\n");
    } else {
        printf("\nTotal students currently out: %d\n", count);
    }
}

/* Updates a pass as returned in-place using fseek() */
static void markStudentReturn(void) {
    FILE *fp = fopen(DATA_FILE, "rb+");
    if (fp == NULL) {
        printf("\nNo pass records found yet.\n");
        return;
    }

    int targetId;
    printf("\n=== Mark Student Return ===\n");
    if (!readInt("Enter Pass ID to mark returned: ", &targetId)) {
        fclose(fp);
        return;
    }

    NightOutPass pass;
    int found = 0;

    while (fread(&pass, sizeof(NightOutPass), 1, fp) == 1) {
        if (pass.passId == targetId) {
            found = 1;
            if (pass.returned) {
                printf("Pass #%d (%s) was already marked returned on %s.\n",
                       pass.passId, pass.studentName, pass.actualReturn);
                fclose(fp);
                return;
            }

            printf("Found Pass #%d: %s (%s) -> %s (Out: %s, Expected: %s)\n",
                   pass.passId, pass.studentName, pass.rollNo,
                   pass.place, pass.dateOut, pass.expectedReturn);

            int dOut, mOut, yOut;
            parseAndValidateDate(pass.dateOut, &dOut, &mOut, &yOut, NULL);

            int dAct, mAct, yAct;
            while (1) {
                readValidDate("Actual Return Date (DD-MM-YYYY): ", pass.actualReturn, &dAct, &mAct, &yAct);
                if (compareDates(dAct, mAct, yAct, dOut, mOut, yOut) >= 0) {
                    break;
                }
                printf("  Actual return date cannot be earlier than Date Out (%s).\n", pass.dateOut);
            }

            pass.returned = 1;

            /* Move file pointer back by one record to overwrite in-place */
            if (fseek(fp, -(long)sizeof(NightOutPass), SEEK_CUR) != 0) {
                perror("fseek failed while updating pass");
                fclose(fp);
                return;
            }
            if (fwrite(&pass, sizeof(NightOutPass), 1, fp) != 1) {
                perror("fwrite failed while updating pass");
                fclose(fp);
                return;
            }

            printf("Pass #%d marked as RETURNED on %s.\n", pass.passId, pass.actualReturn);
            break;
        }
    }

    fclose(fp);
    if (!found) {
        printf("Pass ID #%d not found.\n", targetId);
    }
}

/* Updates pass details (place / expected return date) in-place using fseek() */
static void updatePassDetails(void) {
    FILE *fp = fopen(DATA_FILE, "rb+");
    if (fp == NULL) {
        printf("\nNo pass records found yet.\n");
        return;
    }

    int targetId;
    printf("\n=== Update Pass Record (fseek) ===\n");
    if (!readInt("Enter Pass ID to update: ", &targetId)) {
        fclose(fp);
        return;
    }

    NightOutPass pass;
    int found = 0;

    while (fread(&pass, sizeof(NightOutPass), 1, fp) == 1) {
        if (pass.passId == targetId) {
            found = 1;
            printf("Current details -> Student: %s (%s) | Place: %s | Out: %s | Exp Return: %s\n",
                   pass.studentName, pass.rollNo, pass.place, pass.dateOut, pass.expectedReturn);

            char buf[PLACE_LEN];
            printf("New Place (press Enter to keep '%s'): ", pass.place);
            if (readLine(NULL, buf, sizeof(buf)) && buf[0] != '\0') {
                snprintf(pass.place, sizeof(pass.place), "%s", buf);
            }

            int dOut, mOut, yOut;
            parseAndValidateDate(pass.dateOut, &dOut, &mOut, &yOut, NULL);

            while (1) {
                char dateBuf[32];
                printf("New Expected Return Date (DD-MM-YYYY, Enter to keep '%s'): ", pass.expectedReturn);
                if (!readLine(NULL, dateBuf, sizeof(dateBuf)) || dateBuf[0] == '\0') {
                    break;
                }
                int dRet, mRet, yRet;
                char normalized[DATE_LEN];
                if (!parseAndValidateDate(dateBuf, &dRet, &mRet, &yRet, normalized)) {
                    printf("  Invalid date. Use DD-MM-YYYY.\n");
                    continue;
                }
                if (compareDates(dRet, mRet, yRet, dOut, mOut, yOut) < 0) {
                    printf("  Return date cannot be earlier than Date Out (%s).\n", pass.dateOut);
                    continue;
                }
                snprintf(pass.expectedReturn, sizeof(pass.expectedReturn), "%s", normalized);
                break;
            }

            if (fseek(fp, -(long)sizeof(NightOutPass), SEEK_CUR) != 0) {
                perror("fseek failed while updating pass");
                fclose(fp);
                return;
            }
            if (fwrite(&pass, sizeof(NightOutPass), 1, fp) != 1) {
                perror("fwrite failed while updating pass");
                fclose(fp);
                return;
            }

            printf("Pass #%d updated successfully in-place.\n", pass.passId);
            break;
        }
    }

    fclose(fp);
    if (!found) {
        printf("Pass ID #%d not found.\n", targetId);
    }
}

static void showMonthlyPassCounts(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    if (fp == NULL) {
        printf("\nNo pass records found yet.\n");
        return;
    }

    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    int targetMonth = lt ? (lt->tm_mon + 1) : 1;
    int targetYear = lt ? (lt->tm_year + 1900) : 2026;

    printf("\n=== Monthly Pass Count per Student ===\n");
    char input[32];
    printf("Enter Month and Year (MM YYYY) or press Enter for current (%02d %04d): ",
           targetMonth, targetYear);
    if (readLine(NULL, input, sizeof(input)) && input[0] != '\0') {
        int m = 0, y = 0;
        if (sscanf(input, "%d %d", &m, &y) != 2 || m < 1 || m > 12 || y < 2000 || y > 2100) {
            printf("  Invalid month/year. Using current month (%02d-%04d).\n", targetMonth, targetYear);
        } else {
            targetMonth = m;
            targetYear = y;
        }
    }

    StudentMonthlyCount *list = NULL;
    size_t listLen = 0;
    size_t listCap = 0;
    NightOutPass pass;
    int totalPasses = 0;

    while (fread(&pass, sizeof(NightOutPass), 1, fp) == 1) {
        int d, m, y;
        if (!parseAndValidateDate(pass.dateOut, &d, &m, &y, NULL)) {
            continue;
        }
        if (m != targetMonth || y != targetYear) {
            continue;
        }

        totalPasses++;
        size_t i;
        int matched = 0;
        for (i = 0; i < listLen; i++) {
            if (strEqualsIgnoreCase(list[i].rollNo, pass.rollNo)) {
                list[i].count++;
                matched = 1;
                break;
            }
        }

        if (!matched) {
            if (listLen == listCap) {
                size_t newCap = (listCap == 0) ? 16 : listCap * 2;
                StudentMonthlyCount *tmp = realloc(list, newCap * sizeof(StudentMonthlyCount));
                if (tmp == NULL) {
                    perror("Memory allocation failed");
                    free(list);
                    fclose(fp);
                    return;
                }
                list = tmp;
                listCap = newCap;
            }
            snprintf(list[listLen].rollNo, sizeof(list[listLen].rollNo), "%s", pass.rollNo);
            snprintf(list[listLen].studentName, sizeof(list[listLen].studentName), "%s", pass.studentName);
            list[listLen].count = 1;
            listLen++;
        }
    }

    fclose(fp);

    if (listLen == 0) {
        printf("No passes were issued in %02d-%04d.\n", targetMonth, targetYear);
    } else {
        printf("\nPass Summary for %02d-%04d:\n", targetMonth, targetYear);
        printf("%-15s %-25s %-12s\n", "Roll No", "Student Name", "Passes Taken");
        printf("--------------------------------------------------------\n");
        for (size_t i = 0; i < listLen; i++) {
            printf("%-15s %-25s %-12d\n", list[i].rollNo, list[i].studentName, list[i].count);
        }
        printf("--------------------------------------------------------\n");
        printf("Total Students: %zu | Total Passes Issued: %d\n", listLen, totalPasses);
    }

    free(list);
}

static void viewAllPasses(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    if (fp == NULL) {
        printf("\nNo pass records found yet.\n");
        return;
    }

    NightOutPass pass;
    int count = 0;

    printf("\n=== All Night-Out Passes ===\n");
    while (fread(&pass, sizeof(NightOutPass), 1, fp) == 1) {
        if (count == 0) {
            printTableHeader();
        }
        printPassRow(&pass);
        count++;
    }

    fclose(fp);
    if (count == 0) {
        printf("Register is empty.\n");
    } else {
        printf("\nTotal records: %d\n", count);
    }
}

static void printMenu(void) {
    printf("\n========================================\n");
    printf("   HOSTEL NIGHT-OUT PASS REGISTER\n");
    printf("========================================\n");
    printf("1. Issue Night-Out Pass\n");
    printf("2. Mark Student Return (fseek update)\n");
    printf("3. List Students Still Out\n");
    printf("4. Monthly Pass Count per Student\n");
    printf("5. View All Passes\n");
    printf("6. Update Pass Details (fseek update)\n");
    printf("0. Exit\n");
    printf("----------------------------------------\n");
}

int main(void) {
    int choice;

    while (1) {
        printMenu();
        if (!readInt("Choose an option: ", &choice)) {
            break;
        }

        switch (choice) {
            case 1:
                issueNightOutPass();
                break;
            case 2:
                markStudentReturn();
                break;
            case 3:
                listStudentsCurrentlyOut();
                break;
            case 4:
                showMonthlyPassCounts();
                break;
            case 5:
                viewAllPasses();
                break;
            case 6:
                updatePassDetails();
                break;
            case 0:
                printf("Exiting Hostel Night-Out Pass Register. Goodbye!\n");
                return 0;
            default:
                printf("Invalid option. Please choose 0-6.\n");
                break;
        }
    }

    return 0;
}
