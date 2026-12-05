ARG ROUNDCUBE_IMAGE=roundcube/roundcubemail:1.6.x-apache
FROM ${ROUNDCUBE_IMAGE}

COPY apache-webmail.conf /etc/apache2/sites-available/webmail.conf
RUN a2enmod ssl headers && a2dissite 000-default && a2ensite webmail
