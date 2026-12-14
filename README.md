# DSA-II Case Study 196
## Tree Serialization and Reconstruction

Varun Vijay Galgali · Roll no. 150096725206  
ITM Skills University · B.Tech CSE 2025–29 · Semester III, Sprint II

| Item | Location |
|---|---|
| Algorithm design and correctness proof | Algorithm_Design.pdf |
| Six-page benchmark and analysis report | Final_Report.pdf |
| Four-slide presentation with speaker notes | Presentation.pptx |
| Individual viva practice | Viva_Guide.pdf |
| C++17 source | Source/ |
| Expected outputs, test logs, raw trials, summary, chart and analysis script | Evidence/ |

## Build and reproduce

From the extracted `Case_Study_196` folder, open Terminal. Use a compiler with C++17 support. On macOS, `c++` is available after installing Xcode Command Line Tools.

```sh
c++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic \
  Source/main.cpp Source/tree_codec.cpp -o tree_study
./tree_study demo
./tree_study test
mkdir -p rerun
./tree_study bench > rerun/benchmark_raw.csv
python3 Evidence/analyze.py rerun/benchmark_raw.csv rerun
```

The C++ program uses only the standard library. The analysis script writes the summary with Python 3 and uses matplotlib 3.8 or later for the PNG. Timings vary with hardware and compiler. Expected demo lines and test output are included in `Evidence/`.

The program returns a nonzero exit code if a test or a benchmark verification fails. Both decoders are in `tree_codec.cpp`. `main.cpp` contains the command-line driver, deterministic datasets and independent breadth-first checks. Encoder callers supply a valid, finite, ordered binary tree with consistent indices. The pair encoder requires unique values. Decoders validate their textual input and enforce the limits documented in the design.

## Optional sanitizer rerun

```sh
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  Source/main.cpp Source/tree_codec.cpp -o tree_study_san
./tree_study_san test
```
