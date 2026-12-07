;;; ultra-style.el --- Ultra's C/C++/Python/Prolog style -*- lexical-binding: t; -*-

;; Copyright (C) 2024 EOS di Manlio Morini.
;;
;; This Source Code Form is subject to the terms of the Mozilla Public
;; License, v. 2.0. If a copy of the MPL was not distributed with this file,
;; You can obtain one at http://mozilla.org/MPL/2.0/

;; ----------------------------------------------------------------------------
;; C++
;; ----------------------------------------------------------------------------
(require 'cc-mode)

(add-to-list 'auto-mode-alist '("\\.h\\'" . c++-mode))
(add-to-list 'auto-mode-alist '("\\.tcc\\'" . c++-mode))

(c-add-style "ultra-style"
  '("bsd"
   (c-basic-offset . 2)                      ; indent by two spaces
   (indent-tabs-mode . nil)                  ; use spaces rather than tabs
   (c-offsets-alist . ((innamespace . 0))))) ; suppress namespace indentation

(defun ultra-c++-mode-hook ()
  "Apply Ultra's C++ indentation style."
  (c-set-style "ultra-style"))

(add-hook 'c++-mode-hook #'ultra-c++-mode-hook)

(defface ultra-contract-wrapper-face
  '((t :inherit font-lock-comment-face))
  "Face for contract wrappers like assert, Expects, Ensures.")

(defface ultra-contract-body-face
  '((t :inherit shadow))
  "Face for the body of contract expressions.")

(defconst ultra-contract-regexp
  (rx symbol-start (or "assert" "Expects" "Ensures") "(")
  "Regexp matching the start of a contract expression.")

(defvar font-lock-beg)
(defvar font-lock-end)

(defun ultra-contract-in-comment-or-string-p (pos)
  "Return non-nil if POS is inside a comment or string."
  (save-excursion
    (nth 8 (syntax-ppss pos))))

(defun ultra-contract-keyword-start (open-paren)
  "Return contract keyword start before OPEN-PAREN, or nil."
  (save-excursion
    (goto-char open-paren)
    (skip-syntax-backward "w_")
    (when (and (member (buffer-substring-no-properties (point) open-paren)
                       '("assert" "Expects" "Ensures"))
               (or (= (point) (point-min))
                   (not (memq (char-syntax (char-before))
                              '(?w ?_)))))
      (point))))

(defun ultra-contract-bounds-around (pos)
  "Return contract expression bounds around POS, or nil."
  (save-excursion
    (catch 'bounds
      (let (open-paren)
        (while (setq open-paren (nth 1 (syntax-ppss pos)))
          (let* ((kw-start (ultra-contract-keyword-start open-paren))
                 (close-paren (and kw-start
                                   (ignore-errors
                                     (scan-sexps open-paren 1)))))
            (when (and close-paren (< pos close-paren))
              (throw 'bounds (cons kw-start close-paren)))
            (setq pos open-paren)))))))

(defun ultra-contract-extend-region ()
  "Extend font-lock region to cover multiline contract expressions."
  (let ((changed nil))
    (dolist (pos (list font-lock-beg font-lock-end))
      (let ((bounds (ultra-contract-bounds-around pos)))
        (when bounds
          (when (< (car bounds) font-lock-beg)
            (setq font-lock-beg (car bounds)
                  changed t))
          (when (> (cdr bounds) font-lock-end)
            (setq font-lock-end (cdr bounds)
                  changed t)))))

    (save-excursion
      (goto-char font-lock-beg)
      (while (re-search-forward ultra-contract-regexp font-lock-end t)
        (unless (ultra-contract-in-comment-or-string-p (match-beginning 0))
          (let* ((open-paren (1- (match-end 0)))
                 (close-paren (ignore-errors (scan-sexps open-paren 1))))
            (when (and close-paren (> close-paren font-lock-end))
              (setq font-lock-end close-paren
                    changed t))))))

    changed))

(defun ultra-contract-matcher (limit)
  "Font-lock matcher for contract expressions with balanced parentheses."
  (catch 'matched
    (while (re-search-forward ultra-contract-regexp limit t)
      (unless (ultra-contract-in-comment-or-string-p (match-beginning 0))
        (let* ((kw-start (match-beginning 0))
               (open-paren (1- (point)))
               (close-paren (ignore-errors (scan-sexps open-paren 1))))
          (when (and close-paren (<= close-paren limit))
            (set-match-data
             (list
              kw-start close-paren
              (1+ open-paren) (1- close-paren)))
            (throw 'matched t)))))))

(defconst ultra-contract-font-lock-keywords
  '((ultra-contract-matcher
     (0 'ultra-contract-wrapper-face t)
     (1 'ultra-contract-body-face t)
     (0 (progn
          (put-text-property (match-beginning 0)
                             (match-end 0)
                             'font-lock-multiline
                             t)
          nil)))))

(defun ultra-contract-enable-font-lock ()
  "Enable contract highlighting in the current CC Mode buffer."
  (unless (memq #'ultra-contract-extend-region font-lock-extend-region-functions)
    (font-lock-add-keywords nil ultra-contract-font-lock-keywords 'append)
    (add-hook 'font-lock-extend-region-functions
              #'ultra-contract-extend-region nil t)))

(add-hook 'c-mode-common-hook #'ultra-contract-enable-font-lock)
;; Directory-local settings can load this file after the mode hook has run.
(when c-buffer-is-cc-mode
  (ultra-contract-enable-font-lock))

(defun ultra-configure-flycheck ()
  "Configure Flycheck for the current Ultra C++ buffer."
  (let ((root (locate-dominating-file (or buffer-file-name default-directory)
                                      "misc/ultra-style.el")))
    (when root
      (let* ((src (expand-file-name "src/" root))
             (include-path (list (directory-file-name src)
                                 (expand-file-name "third_party" src)))
             (checker (cond ((executable-find "clang++") 'c/c++-clang)
                            ((executable-find "g++") 'c/c++-gcc))))
        (setq-local flycheck-clang-language-standard "c++23"
                    flycheck-gcc-language-standard "c++23"
                    flycheck-clang-include-path include-path
                    flycheck-gcc-include-path include-path
                    flycheck-checker checker)
        (when (eq checker 'c/c++-clang)
          (setq-local flycheck-clang-args '("-stdlib=libc++")))
        (when (and buffer-file-name (string-match-p "\\.tcc\\'" buffer-file-name))
          (let* ((relative-file (file-relative-name buffer-file-name src))
                 (header-map
                  '(("kernel/layered_population_iterator.tcc" . "kernel/layered_population.h")
                    ("kernel/gp/individual_exon_view.tcc" . "kernel/gp/individual.h")
                    ("kernel/gp/individual_iterator.tcc" . "kernel/gp/individual.h")
                    ("kernel/gp/src/oracle_internal.tcc" . "kernel/gp/src/oracle.h")
                    ("kernel/gp/src/evaluator_internal.tcc" . "kernel/gp/src/evaluator.h")))
                 (mapped-header (cdr (assoc relative-file header-map)))
                 (header (if mapped-header
                             (expand-file-name mapped-header src)
                           (replace-regexp-in-string "\\.tcc\\'" ".h" buffer-file-name))))
            (when (file-exists-p header)
              (pcase checker
                ('c/c++-clang
                 (setq-local flycheck-clang-args
                             (append flycheck-clang-args (list "-include" header))))
                ('c/c++-gcc
                 (let ((args (bound-and-true-p flycheck-gcc-args)))
                   (unless (member header args)
                     (setq-local flycheck-gcc-args
                                 (append args (list "-include" header))))))))))))))

;; ----------------------------------------------------------------------------
;; Python
;; ----------------------------------------------------------------------------
(setq-default python-indent-offset 4)
(setq-default tab-width 4)


;; ----------------------------------------------------------------------------
;; Prolog
;; ----------------------------------------------------------------------------
(add-to-list 'auto-mode-alist '("\\.\\(pl\\|pro\\|lgt\\)\\'" . prolog-mode))


;; ----------------------------------------------------------------------------
;; Mix
;; ----------------------------------------------------------------------------
(setq-default indent-tabs-mode nil)  ;; indent using spaces instead of tabs

(setq-default show-trailing-whitespace t)
(setq-default indicate-empty-lines t)
(column-number-mode 1)

(setq-default fill-column 80)
(add-hook 'prog-mode-hook #'display-fill-column-indicator-mode)

(show-paren-mode 1)

(provide 'ultra-style)
;;; ultra-style.el ends here
