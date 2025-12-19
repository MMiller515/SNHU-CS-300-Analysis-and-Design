//============================================================================
// Name        : ProjectTwo.cpp
// Author      : Michael Miller
// Version     : 2.0
// Description : ABCU Course Planner (Project Two) using a Binary Search Tree
//
// Notes for future maintainers:
// - Input file format (CSV):
//     courseNumber,courseTitle,prereq1,prereq2,...,prereqN
//   Example:
//     CSCI300,Introduction to Algorithms,CSCI200,MATH201
// - Course numbers are treated case-insensitively. We normalize to UPPERCASE.
// - We use a BST keyed by courseNumber so Option 2 prints in sorted order
//   with an in-order traversal (no extra sorting step needed).
//============================================================================

#include <algorithm>      
#include <cctype>         
#include <fstream>        
#include <iostream>       
#include <limits>         
#include <sstream>        
#include <string>         
#include <unordered_set>  
#include <vector>         

using namespace std;

//============================================================================
// Helpers
//============================================================================

// trim(): Remove leading/trailing whitespace.
// This keeps parsing resilient to "CSCI300, Title " or " CSCI300".
static inline string trim(const string& s) {
    size_t start = 0;
    while (start < s.size() && isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }

    size_t end = s.size();
    while (end > start && isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }

    return s.substr(start, end - start);
}

// toUpper(): Normalize course codes so lookups are case-insensitive.
// Example: "csci400" -> "CSCI400"
static inline string toUpper(string s) {
    for (char& ch : s) {
        ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

// splitCSVLine():
// The course CSV used in this class is a "simple CSV":
// - values are separated by commas
// - we do NOT expect quoted fields containing commas
// - blank prereq fields can appear (e.g., trailing ",,")
static vector<string> splitCSVLine(const string& line) {
    vector<string> out;
    string token;
    stringstream ss(line);

    // Split on commas and trim each token.
    while (getline(ss, token, ',')) {
        out.push_back(trim(token));
    }

    return out;
}

//============================================================================
// Course model
//============================================================================

// Course represents one line of the input file.
// prerequisites contains courseNumbers ONLY (titles are looked up later in the BST).
struct Course {
    string courseNumber;            // ex: "CSCI400"
    string courseTitle;             // ex: "Large Software Development"
    vector<string> prerequisites;   // ex: {"CSCI301", "CSCI350"}
};

//============================================================================
// BST Implementation (key: courseNumber)
//============================================================================

// Node: basic BST node with left/right children.
// We store the full Course object at each node, keyed by courseNumber.
struct Node {
    Course course;
    Node* left = nullptr;
    Node* right = nullptr;

    explicit Node(const Course& c) : course(c) {}
};

class CourseBST {
private:
    Node* root = nullptr;

    // destroy(): recursively free all nodes to prevent memory leaks.
    // Called by destructor and clear().
    static void destroy(Node* node) {
        if (!node) return;
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

    // inOrder(): in-order traversal prints keys in ascending order:
    // Left subtree -> Node -> Right subtree
    static void inOrder(Node* node, void (*visit)(const Course&)) {
        if (!node) return;
        inOrder(node->left, visit);
        visit(node->course);
        inOrder(node->right, visit);
    }

    // insert(): recursive BST insert by courseNumber.
    // inserted is set to false if the key already exists (duplicate course number).
    static Node* insert(Node* node, const Course& course, bool& inserted) {
        if (!node) {
            inserted = true;
            return new Node(course);
        }

        if (course.courseNumber < node->course.courseNumber) {
            node->left = insert(node->left, course, inserted);
        } else if (course.courseNumber > node->course.courseNumber) {
            node->right = insert(node->right, course, inserted);
        } else {
            // Duplicate courseNumber (same key). We do not overwrite existing.
            inserted = false;
        }

        return node;
    }

    // search(): iterative search (faster than recursive for simple lookups).
    // Returns pointer to stored Course if found, else nullptr.
    static const Course* search(Node* node, const string& courseNumber) {
        while (node) {
            if (courseNumber == node->course.courseNumber) {
                return &node->course;
            }

            // Decide which branch to follow based on ordering.
            node = (courseNumber < node->course.courseNumber) ? node->left : node->right;
        }
        return nullptr;
    }

public:
    // Destructor ensures all dynamic memory is freed automatically.
    ~CourseBST() { destroy(root); }

    // clear(): wipe the tree so we can reload from a different file.
    void clear() {
        destroy(root);
        root = nullptr;
    }

    // insert(): public wrapper. Returns true if inserted, false if duplicate key.
    bool insert(const Course& course) {
        bool inserted = false;
        root = insert(root, course, inserted);
        return inserted;
    }

    // search(): public wrapper. Accepts a normalized courseNumber (UPPERCASE).
    const Course* search(const string& courseNumber) const {
        return search(root, courseNumber);
    }

    // inOrder(): public traversal helper (used by Option 2 printing).
    void inOrder(void (*visit)(const Course&)) const {
        inOrder(root, visit);
    }
};

//============================================================================
// Loading logic (2-pass validation, then BST insert)
//============================================================================

// loadCoursesFromFile():
// Reads the file, validates formatting + prerequisites, and then loads the BST.
// We do 3 phases here:
// 1) Read lines into memory (rows)
// 2) PASS 1: Validate minimum tokens + collect all courseNumbers
// 3) PASS 2: Validate prerequisites exist
// 4) PASS 3: Build Course objects and insert into BST
//
// Why buffer rows first?
// - We want to validate prereqs BEFORE committing anything to the BST.
// - This keeps the program consistent: either the file loads fully or not at all.
static bool loadCoursesFromFile(const string& fileName, CourseBST& tree) {
    ifstream file(fileName);

    // Always check file open. If it fails, do not proceed.
    if (!file.is_open()) {
        cout << "Error: could not open file '" << fileName << "'." << endl;
        return false;
    }

    // Store tokenized rows so we can do multi-pass validation safely.
    vector<vector<string>> rows;
    rows.reserve(256); // small optimization: reduce reallocations for typical class datasets

    string line;
    while (getline(file, line)) {
        line = trim(line);
        if (line.empty()) continue; // skip blank lines
        rows.push_back(splitCSVLine(line));
    }

    // Close file when done reading.
    file.close();

    if (rows.empty()) {
        cout << "Error: file is empty." << endl;
        return false;
    }

    // PASS 1: Validate formatting and collect course numbers
    // We require at least: courseNumber, courseTitle
    unordered_set<string> courseNums;
    courseNums.reserve(rows.size() * 2);

    for (const auto& tokens : rows) {
        if (tokens.size() < 2) {
            cout << "Error: format error (each line must contain course number and title)." << endl;
            return false;
        }

        // Normalize course number to uppercase for consistent storage + lookup.
        courseNums.insert(toUpper(tokens[0]));
    }

    // PASS 2: Validate that every prerequisite references a course that exists in the file.
    // This prevents printing prereqs that cannot be found later.
    for (const auto& tokens : rows) {
        const string courseNum = toUpper(tokens[0]);

        // tokens[2..end] are prerequisites (if present)
        for (size_t i = 2; i < tokens.size(); ++i) {
            const string prereq = toUpper(tokens[i]);

            // Allow blank cells.
            if (!prereq.empty() && courseNums.find(prereq) == courseNums.end()) {
                cout << "Error: prerequisite " << prereq
                     << " for course " << courseNum
                     << " does not exist in the file." << endl;
                return false;
            }
        }
    }

    // PASS 3: Build Course objects and insert into BST
    // Clear old data first so “reload” does not mix datasets.
    tree.clear();

    for (const auto& tokens : rows) {
        Course c;
        c.courseNumber = toUpper(tokens[0]);
        c.courseTitle = tokens[1];
        c.prerequisites.clear();

        // Read prereqs, ignoring blank entries
        for (size_t i = 2; i < tokens.size(); ++i) {
            const string prereq = toUpper(tokens[i]);
            if (!prereq.empty()) c.prerequisites.push_back(prereq);
        }

        // Duplicate keys are ignored with a warning (matches earlier project expectations).
        if (!tree.insert(c)) {
            cout << "Warning: duplicate course " << c.courseNumber << " ignored." << endl;
        }
    }

    return true;
}

//============================================================================
// Printing helpers to match sample output
//============================================================================

// Header text shown before printing the sorted list (Option 2).
static void printCourseListHeader() {
    cout << "Here is a sample schedule:" << endl << endl;
}

// One-line output for a single course in the list (Option 2).
static void printCourseListLine(const Course& c) {
    cout << c.courseNumber << ", " << c.courseTitle << endl;
}

// printSingleCourse():
// Prints the selected course + its prerequisites.
// Requirements:
// - prompt user for course number
// - print title + prereq numbers
static void printSingleCourse(const CourseBST& tree, const string& userInput) {
    // Normalize user input: trim whitespace and force uppercase.
    const string key = toUpper(trim(userInput));

    // Fast lookup: BST search.
    const Course* course = tree.search(key);
    if (!course) {
        cout << "Course " << key << " not found." << endl;
        return;
    }

    // Print main course line
    cout << course->courseNumber << ", " << course->courseTitle << endl;

    // Handle courses with no prerequisites
    if (course->prerequisites.empty()) {
        cout << "Prerequisites: None" << endl;
        return;
    }

    // Print prereq codes on one line.
    cout << "Prerequisites: ";
    for (size_t i = 0; i < course->prerequisites.size(); ++i) {
        cout << course->prerequisites[i];
        if (i + 1 < course->prerequisites.size()) {
            cout << ", ";
        }
    }
    cout << endl;


    for (const string& prereqCode : course->prerequisites) {
        const Course* prereq = tree.search(prereqCode);
        if (prereq) {
            cout << "  " << prereq->courseNumber << ", " << prereq->courseTitle << endl;
        }
    }
}

//============================================================================
// Main (menu loop matches sample output)
//============================================================================

int main() {
    cout << "Welcome to the course planner." << endl << endl;

    CourseBST tree;
    bool loaded = false;      // Tracks whether we have successfully loaded a file
    string lastFileName;      // Remembers the last filename typed by user (optional convenience)

    // Optional default filename:
    // If the user presses ENTER at the prompt, we try this default.
    const string defaultFileName = "CS 300 ABCU_Advising_Program_Input.csv";

    // ensureLoaded():
    // Central gatekeeper to enforce “must load before print/search”.
    // - If not loaded, prompt for filename and attempt load
    // - Returns true if loaded, false if load failed
    auto ensureLoaded = [&]() -> bool {
        if (loaded) {
            return true;
        }

        cout << "Enter the file name: ";
        getline(cin, lastFileName);
        lastFileName = trim(lastFileName);

        // Allow quick testing: empty input uses default file name.
        if (lastFileName.empty()) {
            lastFileName = defaultFileName;
        }

        loaded = loadCoursesFromFile(lastFileName, tree);
        cout << endl;
        return loaded;
    };

    int choice = 0;

    // Main menu loop continues until user selects 9 (Exit).
    while (choice != 9) {
        // Menu text exactly as assignment sample.
        cout << "1. Load Data Structure." << endl;
        cout << "2. Print Course List." << endl;
        cout << "3. Print Course." << endl;
        cout << "9. Exit" << endl << endl;
        cout << "What would you like to do? ";

        // Robust input handling:
        // If the user types non-numeric input, cin fails.
        if (!(cin >> choice)) {
            cin.clear(); // clear error flags
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Invalid input. Please enter a number." << endl << endl;
            continue;
        }

        // Flush remaining text on the line so future getline() calls work correctly.
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        // Enforce allowed menu options.
        if (choice != 1 && choice != 2 && choice != 3 && choice != 9) {
            cout << choice << " is not a valid option." << endl << endl;
            continue;
        }

        switch (choice) {
        case 1: {
            // Reload behavior:
            // If user chooses option 1 again, we force a fresh load prompt.
            // This supports switching to a different CSV during testing.
            loaded = false;
            ensureLoaded();
            break;
        }

        case 2:
            // Print sorted list (BST in-order traversal gives alphanumeric order by courseNumber).
            if (!ensureLoaded()) break;
            printCourseListHeader();
            tree.inOrder(&printCourseListLine);
            cout << endl;
            break;

        case 3:
            // Lookup and print one course and its prereqs.
            if (!ensureLoaded()) break;

            cout << "What course do you want to know about? ";
            {
                string courseNum;
                getline(cin, courseNum);
                cout << endl;

                printSingleCourse(tree, courseNum);
                cout << endl;
            }
            break;

        case 9:
            // Exit message matches sample output.
            cout << "Thank you for using the course planner!" << endl;
            break;
        }
    }

    return 0;
}
