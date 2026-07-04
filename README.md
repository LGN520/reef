# Reef Project

## Notations

- For stream processing:
    - *Objects* are identified by *keys*.
        - Each *object* has multiple *items*.
        - Each *item* is formed as a *tuple*, including the *key* of the object as well as a *weight*.

- For project engineering:
    - *Parameters* from CLI are dynamic settings for the project.
    - *Defines* from code and *profile.json* are static settings for the project.

- For algorithm:
    - *Reef* refers to ReefCounter, while *ReefSketch* refers to ReefSketch.

## Dependencies

- Operating system.
    - Ubuntu 20.04 (focal).

- Prerequisites.
    - Python 3.11.13.
    - gcc/g++ 9.4.0.
    - CMake 3.20.5.

- Libraries.
    - libboost 1.81.0.
    - libpcap 1.9.1.
    - Tragen 70cd5bb.

## Directory Structure

- `data/`: workload traces.
- `lib/`: third-party libraries.
- `scripts/`: experiment/utility scripts.
- `src`: main src files for most experiments.
- `src2`: additional src files (refer to https://hadjieleftheriou.com/frequent-items/) with engineering optimizations for higher throughput.
    - **NOTE: due to time limitation, we only implement RT/SQ/RR/RS in src2 and only support throughput evaluation.**
    - Pure C implementation without complex features in C++ (e.g., virtual function calls, dynamic memory management, and runtime variant type checking).
    - Optimize memory layout for continous memory access to improve CPU cache locality.
    - Simplified key type to improve CPU cache utilization.

## Installation

- Run `sudo python3 -m scripts.tools.install_prerequisite` to install prerequisites.

- Run `sudo python3 -m scripts.tools.install_lib :$LD_LIBRARY_PATH` to install third-party libraries.
    - Run `cd lib/tragen; python3 tragen_cli.py -c ../../scripts/tragen/video_config.json -d ../../data/tragenvideo` to prepare Akamai video traces by Tragen.

## Compilation

- Run `make all` to compile source code.

## Evaluation

- Trace analysis.
    - Run `python3 -m scripts.exps.exp_motivating`.

- Preprocess for groundtruth.
    - Run `python3 -m scripts.exps.exp_static_preprocess`.

- Evaluation.
    - Overall evaluation.
        - Run `python3 -m scripts.exps.exp_overall_accuracy` for overall accuracy exp.
        - Run `python3 -m scripts.exps.exp_overall_perf` for overall performance exp.
    - Parameter sensitivity.
        - Run `python3 -m scripts.exps.exp_memory_accuracy` for varying memory sizes.
        - Run `python3 -m scripts.exps.exp_k_accuracy` for varying k choices.
        - Run `python3 -m scripts.exps.exp_interval_accuracy` for varying measurement intervals.
        - Run `python3 -m scripts.exps.exp_baseline_accuracy` for baseline parameter tuning.
        - Run `python3 -m scripts.exps.exp_buffermem_accuracy` for varying admission memory ratios.
        - Run `python3 -m scripts.exps.exp_evictfactor_accuracy` for varying eviction factor alpha.
    - Microbenchmark.
        - Run `python3 -m scripts.exps.exp_micro_accuracy` for microbenchmark.
    - Throughput optimization..
        - `cd src2/frequent-items/src && make all`.
        - `cd src2/frequent-items/experiments && bash run-hh-zipf`.
            - See thpt results in `src2/frequent-items/experiments/res/zipf-1.0-0.001-4.res`.
