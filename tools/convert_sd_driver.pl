# Prepares Stephen M Moraco's SD driver for Spin Tools 0.57.3.  Works around two faults of that compiler:
#
#  1. Inline PASM with #ifdef in it can lose a label ("symbol .rxexit not found").  Here the #ifdef parts are resolved
#     beforehand.  Lines keep their numbers.
#  2. +<= and +>= are read wrongly unless they are in brackets: "a +>= 2 AND a +<= 9" gives false for a = 5, with no
#     warning.  Here they get brackets.
#
#  perl convert_sd_driver.pl < original/micro_sd_fat32_fs.spin2 > ../micro_sd_fat32_fs.spin2
#
# Every line changed for reason 2 is listed on the screen: read them.
#
# Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
use strict;
binmode STDIN; binmode STDOUT;
my %defined = (SD_INCLUDE_ASYNC => 1);          # what http_files.spin2 needs; all other options are left out
my (@stack, $changed);
my $live = 1;
my $word = qr/AND|OR|XOR|NOT|IF|IFNOT|ELSEIF|ELSEIFNOT|UNTIL|WHILE|RETURN/i;

sub brackets {
  my ($code) = @_;
  my $pos = 0;
  while (substr($code, $pos) =~ /\+[<>]=(?!>)/) {
    my $i = $pos + $-[0];
    my ($a, $b, $depth) = ($i, $i + 3, 0);
    while ($a > 0) {                            # back to where the left side begins
      my $ch = substr($code, $a - 1, 1);
      if ($ch =~ /[\)\]]/) { $depth++ }
      elsif ($ch =~ /[\(\[]/) { last if $depth == 0; $depth-- }
      elsif ($depth == 0) { last if $ch =~ /[,?]/ || substr($code, 0, $a) =~ /(?:\b$word|&&|\|\||\^\^|:=)$/ }
      $a--;
    }
    $depth = 0;
    while ($b < length $code) {                 # on to where the right side ends
      my $ch = substr($code, $b, 1);
      if ($ch =~ /[\(\[]/) { $depth++ }
      elsif ($ch =~ /[\)\]]/) { last if $depth == 0; $depth-- }
      elsif ($depth == 0) {
        last if $ch =~ /[,?\n]/ || substr($code, $b) =~ /^(?:&&|\|\||\^\^)/;
        last if substr($code, $b - 1, 1) !~ /\w/ && substr($code, $b) =~ /^(?:$word)\b/;
      }
      $b++;
    }
    my $op = substr($code, $i, 3);
    my ($before, $left)  = substr($code, $a, $i - $a) =~ /^(\s*)(.*?)\s*$/;
    my ($right, $after)  = substr($code, $i + 3, $b - $i - 3) =~ /^\s*(.*?)(\s*)$/;
    $before = ' ' if $before eq '' && $a > 0 && substr($code, $a - 1, 1) =~ /\w/;
    $_ = /^\w+$/ ? $_ : "($_)" for $left, $right;
    substr($code, $a, $b - $a) = "$before($left $op $right)$after";
    $pos = $a + length("$before($left ") + 3;
  }
  return $code;
}

while (my $line = <STDIN>) {
  $line =~ s/\r?\n$//;
  if ($line =~ /^\s*#(ifdef|ifndef)\s+(\w+)/) {
    push @stack, $live;
    push @stack, (($1 eq 'ifdef') == exists $defined{$2}) ? 1 : 0;
    $live = $live && $stack[-1];
    $line = '';
  } elsif ($line =~ /^\s*#else/) {
    $stack[-1] = !$stack[-1];
    $live = $stack[-2] && $stack[-1];
    $line = '';
  } elsif ($line =~ /^\s*#endif/) {
    pop @stack;
    $live = pop @stack;
    $line = '';
  } elsif (!$live) {
    $line = '';
  } elsif ($line =~ /^\s*#define\s+(\w+)/) {
    $defined{$1} = 1;
  } elsif ($line =~ /\+[<>]=/) {
    my ($code, $note) = $line =~ /^((?:[^'"]|"[^"]*")*)(.*)$/;
    my $new = brackets($code);
    if ($new ne $code) { $changed++; print STDERR "$.: $new\n"; $line = $new . $note }
  }
  print "$line\n";
}
die "#ifdef without #endif" if @stack;
print "\n' Changed for Spin Tools 0.57.3 by Terry E. Trapp, KE4PJW, with tools/convert_sd_driver.pl: #ifdef parts resolved, brackets around +<= and +>=\n";
print STDERR "$changed lines got brackets\n";
