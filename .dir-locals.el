((nil . ((eval . (let ((root (locate-dominating-file
                             (or buffer-file-name default-directory)
                             "misc/ultra-style.el")))
                   (require 'ultra-style
                            (expand-file-name "misc/ultra-style.el" root))))))
 (c++-mode . ((eval . (ultra-configure-flycheck))))
 (c++-ts-mode . ((eval . (ultra-configure-flycheck)))))
