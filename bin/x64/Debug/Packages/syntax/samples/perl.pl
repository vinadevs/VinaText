#!/usr/bin/perl
use strict;
use warnings;
# comment
my @items = (1, 2, 3);
foreach my $i (@items) {
    print "Item: $i\n" if $i =~ /\d/;
}
